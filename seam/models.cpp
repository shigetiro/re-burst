// SPDX-License-Identifier: GPL-3.0-or-later
// The compiled models bound to the addresses the game's relocators load them at (step 17c; docs/architecture.md, The
// models; preburst_seam.h has the calls). A relocator's bytes are hashed once, before its base is added, as the
// importer hashed the unit it laid out, and the package's entry of the hash (importer/model_store.hpp, the one unit
// the importer and the load both link) is read once: its models are kept by the hash, so the same bytes loaded again,
// at the same address or another, bind the models read already. Each loaded block is kept by its address, missed or
// not, so a load over a block, or a free of the memory it lies in, unbinds everything the block bound first. A unit
// nothing binds stays read, the least recently bound first to go once those idle pass idle_budget bytes of entries.
//
// The game's operator new serves the whole process, and sends what a game thread asks for to the game's heap: every
// call here that may allocate, the kit's among them, runs inside a host scope, so the seam's memory and the models'
// are the host's. The loads, frees and draws are the game's code, one game thread at a time under the CPU token, as
// the kit's table requires; the lock is for the report's counts, which the main thread reads in a window. A draw of a
// bound model only searches the table, without the lock.
//
// The chunk draws' seam (seam/chunk.cpp) finds each tree's binding by its root (preburst_models_find), or by the node
// a walk of one node's subtree begins at, which the kit finds in the tree that holds it. What the game
// writes to a bound model at run time is kept here as values, in place of the bytes (step 17g): the steps of a scroll
// of its texture coordinates summed, a scene's scroll buffer's offset from its copy, the wraps and the texture index
// set in a Ginja model's records, and the bytes stored in a chunk model's polygon list, such as a material's colour
// (preburst_models_plist_scrolled, preburst_models_ginja_scrolled, preburst_models_buffer_collected,
// preburst_models_buffer_offset, preburst_models_ginja_slot, preburst_models_store8 and the rest). Each draw of a tree
// takes the values of its models (preburst_models_tree_values) and hands them to the kit, which moves the coordinates
// by a texture transform, binds the texture written and draws the bytes stored; a load or free over a model forgets
// its values. The
// proportions' blend is drawn the same way (preburst_models_shaped): each
// walk's binding of the blended tree gets a morph whose keys are the samples' compiled models, made while the samples
// are bound and kept by their keys, and its draws draw the morph at the blend's weights (preburst_models_shape). A
// shape motion's draw is drawn so too (preburst_models_shape_motion): the motion walk's binding of the tree gets a
// morph whose keys are the motion's, made at the pair's first draw, and its draws draw it at the frame's weights.
//
// A chunk tree or model the game's code defines in its own data, in the host's memory where no load binds it, is
// compiled once, at its first draw, from the host structures (preburst_models_compile_host,
// sl_ninja_compile_chunk_host) and bound at its root like a load's, for as long as the run; each one so compiled, or
// refused, is logged and counted.
#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include "model_store.hpp"

#include <sonar/alloc.h>
#include <sonar/dev/alloc.h>
#include <sonar/endian.h>
#include <sonar/fs.h>
#include <sonar/hash.h>
#include <sonar/kit/dolphin_os/dolphin_os.h>
#include <sonar/kit/ninja/ninja.h>
#include <sonar/log.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <dlfcn.h>
#elif defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
#if defined(__DREAMCAST__)
#include <malloc.h>
#include <sonar/kit/card/card.h>
#include <sonar/time.h>
#include <unistd.h>
extern uintptr_t _arch_mem_top;
#endif

namespace {

using namespace preburst_import;

// The entries' bytes kept read while nothing binds their models.
#if defined(__DREAMCAST__)
constexpr uint64_t idle_budget = 0;
#else
constexpr uint64_t idle_budget = 16u << 20;
#endif
// The distinct missed files and unbound models the report lists; the counts go on past them.
constexpr size_t misses_kept = 4096, unbound_kept = 4096;
// The roots of the host's memory tried for a compile (preburst_models_compile_host) whose logs are kept; tries past
// them are counted alone.
constexpr size_t host_tried_kept = 4096;
constexpr size_t name_most = 24;

const char* const relocator_names[PREBURST_RELOCATORS] = {"chunk", "resource", "rel", "pointers", "data_block"};

struct HostScope {
    HostScope() { sl_mem_host_scope_begin(); }
    ~HostScope() { sl_mem_host_scope_end(); }
    HostScope(const HostScope&) = delete;
    HostScope& operator=(const HostScope&) = delete;
};

void copy_name(char (&out)[name_most], const char* name) {
    out[0] = '\0';
    if (name != nullptr)
        std::snprintf(out, sizeof out, "%s", name);
}

// One compile of a unit, ready to bind at a block's address: the root's offset, the walk the kit takes, the model,
// the offsets of the nodes' models with their indices in it, and a tree's NJS_OBJECTs' other than its root's.
struct Compile {
    uint32_t root;
#if defined(__DREAMCAST__)
    uint32_t first_node = 0;
    uint32_t first_inner = 0;
    uint16_t model = 0;
    uint16_t node_count = 0;
    uint16_t inner_count = 0;
    uint8_t walk_raw = 0;
    uint8_t flags = 0; // bit 0: tree, bit 1: ginja
    uint32_t walk() const {
        return walk_raw == 1 ? SL_NINJA_COMPILE_MOTION : walk_raw == 2 ? SL_NINJA_COMPILE_MODEL : 0u;
    }
    bool is_tree() const { return (flags & 1u) != 0; }
    bool is_ginja() const { return (flags & 2u) != 0; }
#else
    uint32_t walk;
    bool tree;
    bool ginja;
    uint32_t model;
    std::vector<std::pair<uint32_t, uint32_t>> nodes;
    std::vector<uint32_t> inner;
#endif
};

// The models read from one entry, kept by the hash of the bytes they were compiled from.
struct Unit {
    uint64_t hash = 0;
    uint32_t size = 0;
    uint64_t entry_bytes = 0;
    uint64_t model_bytes = 0;
    uint64_t sections = 0;
    uint64_t vertices = 0;
    sl_draw_class cls = SL_DRAW_CLASS_UNKNOWN; // its file's, as the entry gives it (step 17f)
    uintptr_t image = 0; // for a tree compiled from a loaded image's data, the image's base; 0 for the rest
    std::vector<Compile> compiles;
    std::vector<sl_ninja_model*> models;
    uint64_t refs = 0; // bindings held
    bool idle = false;
    std::list<Unit*>::iterator idle_at;
#if defined(__DREAMCAST__)
    bool lazy = false;
    uint16_t unit_id = 0;
    uint64_t block_refs = 0;
    uint32_t last_use = 0;
    std::vector<std::pair<uint32_t, uint32_t>> model_locs;
    std::vector<uint16_t> model_fail_s; // allocated lazily only on OOM
    std::vector<uint8_t> model_last_tick;
    std::vector<std::pair<uint32_t, uint32_t>> flat_nodes;
    std::vector<uint32_t> flat_inner;
    ~Unit();
#endif
};

#if defined(__DREAMCAST__)
constexpr uint32_t dc_unit_table_cap = 1024u;
Unit* dc_unit_table[dc_unit_table_cap] = {};

Unit::~Unit() {
    if (unit_id > 0 && unit_id < dc_unit_table_cap && dc_unit_table[unit_id] == this)
        dc_unit_table[unit_id] = nullptr;
}

void* dc_pack_user(Unit* u, uint32_t midx) {
    if (u == nullptr)
        return nullptr;
    if (u->unit_id == 0) {
        for (uint32_t i = 1; i < dc_unit_table_cap; ++i) {
            if (dc_unit_table[i] == nullptr) {
                dc_unit_table[i] = u;
                u->unit_id = static_cast<uint16_t>(i);
                break;
            }
        }
    }
    return reinterpret_cast<void*>((static_cast<uintptr_t>(u->unit_id) << 22) | (midx & 0x3FFFFFu));
}

Unit* dc_unpack_unit(void* user) {
    const uintptr_t raw = reinterpret_cast<uintptr_t>(user);
    const uint32_t id = static_cast<uint32_t>(raw >> 22);
    return (id > 0 && id < dc_unit_table_cap) ? dc_unit_table[id] : nullptr;
}

uint32_t dc_unpack_midx(void* user) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(user) & 0x3FFFFFu); }
#endif

// A block a relocator relocated: its bytes' hash and the unit read for it, NULL for a miss; and whether the polygon
// lists of its chunk models are listed (State::lists).
struct Block {
    uint32_t size;
    int32_t relocator;
    uint64_t hash;
    Unit* unit;
    char name[name_most];
    bool listed;
};

struct Miss {
    int32_t relocator;
    uint32_t size;
    uint64_t count;
    char name[name_most];
};

// A model drawn that nothing bound, with where it lay when first drawn.
struct Unbound {
    uint64_t count;
    int32_t ginja;
    int32_t relocator; // -1 when no relocated block holds it
    uint64_t hash;
    uint64_t offset; // in the block, or in the console's main memory
    int32_t console;
    char name[name_most];
};

// A morph of a blended tree's binding under one walk, for one set of samples: NULL where it could not be made.
struct ShapeMorph {
    uint64_t keys[3]; // the samples' models' keys (sl_ninja_model_key)
    uint64_t nodes;   // the hash of the moved nodes' mask
    sl_ninja_morph* morph;
    uint64_t used; // the blend that last drew by it
};

// The morphs a blended tree's binding holds for the most sets of samples a walk, the least recently used first to go:
// the character maker's sliders move between neighbouring regions' samples.
#if defined(__DREAMCAST__)
constexpr size_t shape_morphs_kept = 2;
#else
constexpr size_t shape_morphs_kept = 8;
#endif

// A tree the game blends: the weights of its last blend, and for the static walk [0] and the motion walk [1] the model
// bound, the morphs made, and the one its draws draw by, NULL when none could be made.
struct Shape {
    float weights[3] = {};
    const sl_ninja_model* bases[2] = {};
    sl_ninja_morph* drawn[2] = {};
    std::vector<ShapeMorph> morphs[2];
    std::vector<uintptr_t> blended; // the models its blends wrote, each once
};

// A shape motion's morph of a tree's binding under the motion walk (preburst_models_shape_motion): the shape made from
// the motion's keys for the binding's model, NULL where none could be made.
struct ShapeMotion {
    uintptr_t root;
    const sl_ninja_model* base;
    sl_ninja_shape* shape;
};

// What the game wrote to a model, as the values its draws take in place of the bytes (step 17g).
struct Written {
    struct Scroll {
        uint16_t texture;
        int16_t s, t;
        bool unclamp = false; // a scroll_chunk_plist_uvs cleared the texture chunks' clamps
        bool operator==(const Scroll&) const = default;
    };
    // A chunk model's: scroll_chunk_plist_uvs's steps summed as the console's 16-bit coordinates sum them, for each
    // texture index a scroll named, or a StripBufferPair's copy plus its offset (preburst_models_strips_offset).
    std::vector<Scroll> scrolls;
    // A Ginja model's: scroll_ginja_mesh_uvs's steps summed the same way; the lists whose first record's wraps its
    // rewrite set to repeat, bit 0 the primary and bit 1 the secondary; and the lists whose first record's texture
    // index set_ginja_model_texture_slot set, with the index.
    int16_t s = 0, t = 0;
    bool scrolled = false;
    uint8_t repeats = 0;
    uint8_t slotted = 0;
    uint32_t slot = 0;
    // A chunk model's: the bytes the game stored in its polygon list (preburst_models_store8 and the rest), by their
    // offset from the list's start in the console's order, each the console's byte; a byte stored as the model's own
    // is not kept.
    std::map<uint32_t, uint8_t> bytes;
    bool operator==(const Written&) const = default;
};

// A polygon list of bound chunk models, in the host's order (sl_ninja_chunk_list_to_host): where it ends, past its end
// chunk, and the models whose list it is.
struct List {
    uintptr_t end;
    std::vector<uintptr_t> models;
};

// A Ginja model a UvScrollBuffer collected, with the steps its texture coordinates had summed at the collect: the
// buffer's copy of them, from which each offset of the buffer sets them again (preburst_models_buffer_offset).
struct BufferModel {
    uintptr_t model;
    int16_t s, t;
};

// A chunk model a StripBufferPair collected strips of, with the index of the texture they follow and the steps its
// coordinates of that texture had summed at the collect: the pair's copy of them, from which each of its scrolls sets
// them again (preburst_models_strips_offset).
struct PairModel {
    uintptr_t model;
    uint16_t texture;
    int16_t s, t;
};

// A model a drawing run of the draw distance wrote (preburst_models_keep), with its values before the run's first write
// to it, and whether the trial wrote it again.
struct Kept {
    uintptr_t model;
    bool had; // the model had values before the run
    bool again;
    Written before;
};

struct State {
    std::mutex lock;
    sl_ninja_bindings* table = nullptr;
    std::unordered_map<uint64_t, std::unique_ptr<Unit>> units;
    std::unordered_map<uint64_t, Miss> misses;
    std::map<uintptr_t, Block> blocks;
    std::list<Unit*> idle; // the least recently bound first
    uint64_t idle_bytes = 0;
    std::unordered_map<uintptr_t, Unbound> unbound;
    // The models the game wrote, with the values written. Changed by the game's threads under the lock, and read by
    // the game's draws without it, as the shapes are.
    std::map<uintptr_t, Written> written;
    std::atomic<uint64_t> written_count{0};
    uintptr_t written_low = UINTPTR_MAX, written_high = 0; // the addresses `written` has held lie between them
    // The open drawing run's log (preburst_models_keep): 0 none, 1 the run, 2 its trial; only the writes of the thread
    // that began it are logged.
    std::vector<Kept> kept;
    int keeping = 0;
    std::thread::id keeper;
    // The chunk models bound whose polygon list is at the key, found at the list's first scroll.
    std::map<uintptr_t, std::vector<uintptr_t>> plists;
    // The Ginja models each UvScrollBuffer collected, by the buffer's address, each with its values at the collect
    // (preburst_models_buffer_collected).
    std::map<uintptr_t, std::vector<BufferModel>> buffers;
    // The chunk models each StripBufferPair collected strips of, by the pair's address, each with its values at the
    // collect (preburst_models_strips_collected), and the lists whose strips no uv offset moves, each logged once.
    std::map<uintptr_t, std::vector<PairModel>> pairs;
    std::set<uintptr_t> pair_logged;
    // The models preburst_models_bind_compiled and preburst_models_compile_host bound, which no block holds: the
    // tests' trees and the game's code's.
    std::set<uintptr_t> compiled;
    // The roots and walks preburst_models_compile_host tried, bound or not: each is tried once.
    std::set<std::pair<uintptr_t, uint32_t>> host_tried;
    // The polygon lists of bound chunk models by their starts, found at a store into them: the lists of a block's
    // models listed at the first store into the block (Block::listed), and those of `compiled` at a store into no
    // block, each such model once (compiled_listed).
    std::map<uintptr_t, List> lists;
    std::set<uintptr_t> compiled_listed;
    // What preburst_models_tree_values gave last.
    std::vector<sl_ninja_uv_offset> uv_offsets;
    std::vector<sl_ninja_texture_write> texture_writes;
    std::vector<sl_ninja_list_write> list_writes;
    std::map<uintptr_t, Shape> shapes; // the blended trees, by their roots
    std::atomic<uint64_t> shape_count{0};
    uint64_t shape_uses = 0;
    std::unordered_set<uintptr_t> shaped_models;                 // the blended trees' blended models
    std::map<uintptr_t, std::vector<ShapeMotion>> shape_motions; // by the motions' addresses
    preburst_models_counts counts{};
#if defined(__DREAMCAST__)
    struct LazyEntry {
        Unit* unit = nullptr;
        uint32_t model_idx = 0;
        uint32_t bytes = 0;
        uint8_t loaded_tick = 0;
        uint8_t has_source = 0;
    };
    std::vector<LazyEntry> lazy_lru;
    uint64_t lazy_bytes = 0;
    uint32_t frame_id = 1;
    uint32_t last_force_evict_ms = 0;
#endif
    uint64_t written_bloom = 0;
};

inline uint64_t written_bloom_mask(uintptr_t addr) {
    const uint32_t h1 = static_cast<uint32_t>((addr >> 2) * 2654435761u);
    const uint32_t h2 = static_cast<uint32_t>((addr >> 6) * 2246822519u);
    return (uint64_t{1} << (h1 & 63u)) | (uint64_t{1} << (h2 & 63u));
}

static_assert(SL_DRAW_CLASS_HUD + 1 == PREBURST_DRAW_CLASSES, "a class of core's past the seam's counts");

// The class a seam set over the draws' (preburst_draw_class_over). The game's thread.
sl_draw_class class_over = SL_DRAW_CLASS_UNKNOWN;

std::atomic<State*> state_now{nullptr};

// The state, made on first use; inside a host scope.
State& state() {
    State* s = state_now.load(std::memory_order_acquire);
    if (s != nullptr)
        return *s;
    static std::mutex making;
    const std::lock_guard<std::mutex> hold(making);
    s = state_now.load(std::memory_order_acquire);
    if (s == nullptr) {
        s = new State;
        s->table = sl_ninja_bindings_create();
        if (s->table == nullptr)
            SL_ERROR("preburst.models", "the bindings' table cannot be made: out of memory");
        state_now.store(s, std::memory_order_release);
    }
    return *s;
}

// The base of the loaded image, the executable or a library, whose own data or code holds p, or 0 where none does: the
// host's stack and heap, the console's memory, and every host whose loader gives no such answer.
uintptr_t image_of(const void* p) {
#if defined(__unix__) || defined(__APPLE__)
    Dl_info info{};
    if (p != nullptr && dladdr(p, &info) != 0)
        return reinterpret_cast<uintptr_t>(info.dli_fbase);
#elif defined(_WIN32)
    HMODULE module = nullptr;
    if (p != nullptr &&
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCSTR>(p), &module) != 0) {
        return reinterpret_cast<uintptr_t>(module);
    }
#else
    (void)p;
#endif
    return 0;
}

const char* walk_name(uint32_t walk) {
    return walk == SL_NINJA_COMPILE_MOTION ? "motion" : walk == SL_NINJA_COMPILE_MODEL ? "model" : "static";
}

uint64_t elapsed_ns(std::chrono::steady_clock::time_point since) {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - since).count());
}

void release(State& s, Unit& unit) {
#if defined(__DREAMCAST__)
    std::erase_if(s.lazy_lru, [&](const State::LazyEntry& e) {
        if (e.unit != &unit)
            return false;
        s.lazy_bytes = s.lazy_bytes > e.bytes ? s.lazy_bytes - e.bytes : 0;
        return true;
    });
#endif
    for (sl_ninja_model* model : unit.models) {
        if (model != nullptr)
            sl_ninja_model_release(model);
    }
    ++s.counts.released;
}

// Called by the table for each binding an unbind removes: a unit nothing binds goes idle.
void unbound_one(const sl_ninja_binding* binding, void* context) {
    State& s = *static_cast<State*>(context);
#if defined(__DREAMCAST__)
    Unit* unit_ptr = dc_unpack_unit(binding->user);
    if (unit_ptr == nullptr)
        return;
    Unit& unit = *unit_ptr;
#else
    Unit& unit = *static_cast<Unit*>(binding->user);
#endif
    ++s.counts.unbinds;
    --s.counts.class_bindings[unit.cls];
    if (unit.refs > 0 && --unit.refs == 0 && !unit.idle
#if defined(__DREAMCAST__)
        && unit.block_refs == 0
#endif
    ) {
        unit.idle = true;
        unit.idle_at = s.idle.insert(s.idle.end(), &unit);
        s.idle_bytes += unit.entry_bytes;
    }
}

void take_from_idle(State& s, Unit& unit) {
    if (!unit.idle)
        return;
    s.idle.erase(unit.idle_at);
    s.idle_bytes -= unit.entry_bytes;
    unit.idle = false;
}

// Releases the units idle longest while the idle pass the budget.
void trim_idle(State& s) {
    while (s.idle_bytes > idle_budget && !s.idle.empty()) {
        Unit* unit = s.idle.front();
        take_from_idle(s, *unit);
        release(s, *unit);
        s.units.erase(unit->hash);
    }
}

void destroy_morphs(std::vector<ShapeMorph>& morphs) {
    for (ShapeMorph& m : morphs)
        sl_ninja_morph_destroy(m.morph);
    morphs.clear();
}

void destroy_shape(Shape& shape) {
    for (std::vector<ShapeMorph>& morphs : shape.morphs)
        destroy_morphs(morphs);
}

// Forgets every block that overlaps [start, start + size), unbinding what each bound, the morphs of the blended trees
// whose roots lie in it, and the shape motions' morphs whose motions or trees lie in it. Blocks never overlap one
// another, as each load forgets those its bytes overlap before it is kept.
void forget(State& s, uintptr_t start, uint64_t size) {
    preburst_model_check_forget(reinterpret_cast<const void*>(start), size);
    auto it = s.blocks.lower_bound(start);
    if (it != s.blocks.begin()) {
        auto before = std::prev(it);
        if (before->first + before->second.size > start)
            it = before;
    }
    while (it != s.blocks.end() && it->first < start + size) {
        if (it->second.unit != nullptr) {
            Unit* unit = it->second.unit;
            if (s.table != nullptr)
                sl_ninja_bindings_unbind(s.table, it->first, it->second.size, unbound_one, &s);
#if defined(__DREAMCAST__)
            if (unit->lazy && unit->block_refs > 0 && --unit->block_refs == 0 && unit->refs == 0 && !unit->idle) {
                unit->idle = true;
                unit->idle_at = s.idle.insert(s.idle.end(), unit);
                s.idle_bytes += unit->entry_bytes;
            }
#else
            (void)unit;
#endif
        }
        it = s.blocks.erase(it);
    }
    const auto written_from = s.written.lower_bound(start), written_to = s.written.lower_bound(start + size);
    if (written_from != written_to) {
        // A list scrolled for a model in the range, wherever the list lies, is looked for again at its next scroll.
        std::erase_if(s.plists, [&](const auto& listed) {
            return std::any_of(listed.second.begin(), listed.second.end(),
                               [&](uintptr_t model) { return model >= start && model - start < size; });
        });
        s.written.erase(written_from, written_to);
    }
    // A model forgotten while a drawing run is open keeps no values for the run to put back.
    std::erase_if(s.kept, [&](const Kept& k) { return k.model >= start && k.model - start < size; });
    if (s.written.empty()) {
        s.written_low = UINTPTR_MAX;
        s.written_high = 0;
        s.written_bloom = 0;
    }
    s.written_count.store(s.written.size(), std::memory_order_relaxed);
    s.plists.erase(s.plists.lower_bound(start), s.plists.lower_bound(start + size));
    // A buffer freed, or a model of one, is forgotten; a buffer made again at the address collects its models again.
    s.buffers.erase(s.buffers.lower_bound(start), s.buffers.lower_bound(start + size));
    for (auto& [buffer, models] : s.buffers)
        std::erase_if(models, [&](const BufferModel& m) { return m.model >= start && m.model - start < size; });
    s.pairs.erase(s.pairs.lower_bound(start), s.pairs.lower_bound(start + size));
    for (auto& [pair, models] : s.pairs)
        std::erase_if(models, [&](const PairModel& m) { return m.model >= start && m.model - start < size; });
    s.compiled.erase(s.compiled.lower_bound(start), s.compiled.lower_bound(start + size));
    for (auto shape = s.shapes.lower_bound(start); shape != s.shapes.end() && shape->first < start + size;) {
        destroy_shape(shape->second);
        shape = s.shapes.erase(shape);
    }
    s.shape_count.store(s.shapes.size(), std::memory_order_relaxed);
    s.shaped_models.clear();
    for (auto& [root, shape] : s.shapes) {
        std::erase_if(shape.blended, [&](uintptr_t model) { return model >= start && model - start < size; });
        s.shaped_models.insert(shape.blended.begin(), shape.blended.end());
    }
    const auto within = [&](uintptr_t at) { return at >= start && at - start < size; };
    for (auto motion = s.shape_motions.begin(); motion != s.shape_motions.end();) {
        std::erase_if(motion->second, [&](const ShapeMotion& m) {
            if (!within(motion->first) && !within(m.root))
                return false;
            sl_ninja_shape_destroy(m.shape);
            return true;
        });
        motion = motion->second.empty() ? s.shape_motions.erase(motion) : std::next(motion);
    }
    // A list in the range is gone; one of a model in the range lists that model no more.
    s.lists.erase(s.lists.lower_bound(start), s.lists.lower_bound(start + size));
    for (auto list = s.lists.begin(); list != s.lists.end();) {
        std::erase_if(list->second.models, within);
        list = list->second.models.empty() ? s.lists.erase(list) : std::next(list);
    }
    s.compiled_listed.erase(s.compiled_listed.lower_bound(start), s.compiled_listed.lower_bound(start + size));
}

// The morph of the shape motion at motion for the tree bound as base, from its rows, one a node of the base's without
// SL_NINJA_EVAL_SHAPE_SKIP: NULL, logged, where it cannot be made.
sl_ninja_shape* make_shape_motion(State& s, const sl_ninja_binding& base, const void* motion) {
    ++s.counts.shape_motions;
    const sl_ninja_model_node* nodes = nullptr;
    const uint32_t node_count = sl_ninja_model_nodes(base.model, &nodes);
    uint32_t row_count = 0;
    for (uint32_t n = 0; n < node_count; ++n)
        row_count += (nodes[n].node.flags & SL_NINJA_EVAL_SHAPE_SKIP) == 0 ? 1u : 0u;
    std::vector<sl_ninja_shape_row> rows(row_count);
    const uint32_t key_count = preburst_shape_motion_rows(motion, rows.data(), row_count, nullptr, 0);
    std::vector<sl_ninja_shape_key> keys(key_count);
    preburst_shape_motion_rows(motion, rows.data(), row_count, keys.data(), key_count);
    sl_ninja_shape_desc desc{};
    desc.struct_size = sizeof desc;
    desc.base = base.model;
    desc.rows = rows.data();
    desc.row_count = row_count;
    sl_ninja_shape* shape = nullptr;
    const sl_result r = key_count == 0 ? SL_ERROR_UNSUPPORTED : sl_ninja_shape_create(&desc, &shape);
    if (r != SL_OK) {
        ++s.counts.shape_motion_failures;
        SL_ERROR("preburst.models",
                 "the shape motion at %p cannot move the tree at %p on the kit (%u rows, %u keys): %s; the game's path "
                 "draws it",
                 motion, reinterpret_cast<const void*>(static_cast<uintptr_t>(base.root)), row_count, key_count,
                 sl_result_string(r));
        return nullptr;
    }
    ++s.counts.shape_motion_morphs;
    return shape;
}

#if defined(__DREAMCAST__)
const sl_ninja_binding* ensure_lazy_bound_locked(State& s, uintptr_t at, uint32_t walk, bool allow_inner,
                                                 bool keep_source = false);
void evict_lazy_models_locked(State& s, uint64_t target_bytes, size_t min_keep, Unit* protect_unit,
                              uint32_t protect_idx, bool force_recent);
uint32_t dc_free_ram_bytes();
bool lazy_model_pinned(const State& s, const sl_ninja_model* model);
#endif

// The morph of the tree bound as base under walk w, of the samples at samples, moving the nodes of the blended models
// at models: one made already for the same samples' models and nodes, else one made now. NULL when it cannot be made.
sl_ninja_morph* shape_morph(State& s, Shape& shape, int w, const sl_ninja_binding& base, const void* const samples[3],
                            const void* const* models, uint32_t count) {
    const uint32_t node_count = sl_ninja_model_nodes(base.model, nullptr);
    std::vector<uint32_t> mask((node_count + 31) / 32, 0u);
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t first = 0;
        const uint32_t found = sl_ninja_binding_find_node(&base, reinterpret_cast<uintptr_t>(models[i]), &first);
        for (uint32_t k = 0; k < found; ++k) {
            const uint32_t n = base.nodes[first + k].index;
            mask[n / 32] |= 1u << (n % 32);
        }
    }
    const sl_ninja_model* keys[3] = {};
    ShapeMorph made{{}, sl_hash_xxh3(mask.data(), mask.size() * sizeof(uint32_t), 0), nullptr, ++s.shape_uses};
    bool bound = true;
#if defined(__DREAMCAST__)
    struct SampleLoc {
        Unit* unit = nullptr;
        uint32_t midx = 0;
    };
    SampleLoc locs[3];
    sl_ninja_model* temp_samples[3] = {};
    auto release_temp_samples = [&]() {
        for (int k = 0; k < 3; ++k) {
            if (temp_samples[k] != nullptr) {
                sl_ninja_model_release(temp_samples[k]);
                temp_samples[k] = nullptr;
            }
        }
    };
    // Resolve sample identities without disc I/O first so cached morphs hit O(1) every frame.
    for (int k = 0; k < 3; ++k) {
        const sl_ninja_binding* sample =
            sl_ninja_bindings_find(s.table, reinterpret_cast<uintptr_t>(samples[k]), base.walk);
        if (sample != nullptr && sample->model != nullptr) {
            keys[k] = sample->model;
            made.keys[k] = sl_ninja_model_key(keys[k]);
        } else {
            const uintptr_t at = reinterpret_cast<uintptr_t>(samples[k]);
            auto bit = s.blocks.upper_bound(at);
            Unit* u = nullptr;
            const Compile* matched = nullptr;
            if (bit != s.blocks.begin()) {
                --bit;
                if (at < bit->first + bit->second.size && bit->second.unit != nullptr && bit->second.unit->lazy) {
                    u = bit->second.unit;
                    const uint32_t rel = static_cast<uint32_t>(at - bit->first);
                    for (const Compile& c : u->compiles) {
                        if (c.walk() == base.walk && c.root == rel) {
                            matched = &c;
                            break;
                        }
                    }
                }
            }
            if (u != nullptr && matched != nullptr && matched->model < u->models.size()) {
                const uint32_t midx = matched->model;
                bool has_src = false;
                if (u->models[midx] != nullptr) {
                    for (const State::LazyEntry& e : s.lazy_lru) {
                        if (e.unit == u && e.model_idx == midx) {
                            has_src = e.has_source != 0;
                            break;
                        }
                    }
                }
                if (u->models[midx] != nullptr && has_src) {
                    keys[k] = u->models[midx];
                    made.keys[k] = sl_ninja_model_key(keys[k]);
                } else {
                    locs[k] = {u, midx};
                    made.keys[k] = (u->hash ^ (static_cast<uint64_t>(midx + 1u) * 0x9E3779B97F4A7C15ull)) | 1ull;
                }
            } else {
                made.keys[k] = 0;
                bound = false;
            }
        }
    }
    std::vector<ShapeMorph>& morphs = shape.morphs[w];
    for (ShapeMorph& m : morphs) {
        if (std::equal(std::begin(m.keys), std::end(m.keys), std::begin(made.keys)) && m.nodes == made.nodes) {
            m.used = made.used;
            ++s.counts.shape_reused;
            return m.morph;
        }
    }
    // Cache miss: load any missing proportion sample models source-only (nodes/terms/values, zero GPU meshes) and
    // free them immediately after sl_ninja_morph_create(), saving ~1.2 MiB of peak Main RAM.
    if (bound) {
        for (int k = 0; k < 3; ++k) {
            if (keys[k] != nullptr)
                continue;
            Unit* u = locs[k].unit;
            const uint32_t midx = locs[k].midx;
            const auto [off, mbytes] = u->model_locs[midx];
            const std::string path = "game:" + model_entry_path(u->hash);
            sl_file file{};
            if (sl_fs_open(path.c_str(), 0, &file) == SL_OK) {
                sl_ninja_model* tmp = nullptr;
                sl_result read = SL_ERROR_OUT_OF_MEMORY;
                for (int attempt = 0; attempt < 3; ++attempt) {
                    uint8_t* raw = mbytes > 0 ? static_cast<uint8_t*>(std::malloc(mbytes)) : nullptr;
                    if (mbytes == 0 || raw != nullptr) {
                        size_t got = 0;
                        const sl_result mr = mbytes > 0 ? sl_fs_read(file, off, raw, mbytes, &got) : SL_OK;
                        if (mr == SL_OK && got == mbytes) {
                            read = sl_ninja_model_read_source_only(raw, mbytes, std::free, &tmp);
                        } else {
                            std::free(raw);
                            read = mr != SL_OK ? mr : SL_ERROR_IO;
                        }
                    }
                    if (read == SL_OK || read != SL_ERROR_OUT_OF_MEMORY)
                        break;
                    sl_memcard_trim_cache();
                    trim_idle(s);
                    const size_t before_ev = s.lazy_lru.size();
                    evict_lazy_models_locked(s, 0, 1, u, midx, false);
                    if (s.lazy_lru.size() == before_ev)
                        evict_lazy_models_locked(s, 0, 1, u, midx, true);
                    if (s.lazy_lru.size() == before_ev)
                        break;
                }
                sl_fs_close(file);
                if (read == SL_OK && tmp != nullptr) {
                    temp_samples[k] = tmp;
                    keys[k] = tmp;
                } else {
                    bound = false;
                }
            } else {
                bound = false;
            }
        }
    }
#else
    for (int k = 0; k < 3; ++k) {
        const sl_ninja_binding* sample =
            sl_ninja_bindings_find(s.table, reinterpret_cast<uintptr_t>(samples[k]), base.walk);
        keys[k] = sample != nullptr ? sample->model : nullptr;
        made.keys[k] = sl_ninja_model_key(keys[k]);
        bound = bound && sample != nullptr;
    }
    // A set of samples whose morph could not be made, an unbound sample's key 0 among them, is kept with none, so a
    // blend of the same samples again does not try again.
    std::vector<ShapeMorph>& morphs = shape.morphs[w];
    for (ShapeMorph& m : morphs) {
        if (std::equal(std::begin(m.keys), std::end(m.keys), std::begin(made.keys)) && m.nodes == made.nodes) {
            m.used = made.used;
            ++s.counts.shape_reused;
            return m.morph;
        }
    }
#endif
    sl_result r = SL_ERROR_NOT_FOUND;
    if (bound) {
        sl_ninja_morph_desc desc{};
        desc.struct_size = sizeof desc;
        desc.base = base.model;
        desc.keys = keys;
        desc.key_count = 3;
        desc.flags = SL_NINJA_MORPH_NORMALIZE;
        desc.moved_nodes = mask.data();
        r = sl_ninja_morph_create(&desc, &made.morph);
#if defined(__DREAMCAST__)
        if (r == SL_ERROR_OUT_OF_MEMORY) {
            sl_memcard_trim_cache();
            trim_idle(s);
            evict_lazy_models_locked(s, 0, 1, nullptr, 0, false);
            r = sl_ninja_morph_create(&desc, &made.morph);
        }
        if (r == SL_ERROR_OUT_OF_MEMORY) {
            evict_lazy_models_locked(s, 0, 1, nullptr, 0, true);
            r = sl_ninja_morph_create(&desc, &made.morph);
        }
#endif
    }
    if (r != SL_OK) {
        ++s.counts.shape_failures;
        uint32_t nodes[3] = {};
        for (int k = 0; k < 3; ++k)
            nodes[k] = keys[k] != nullptr ? sl_ninja_model_nodes(keys[k], nullptr) : 0u;
        SL_ERROR("preburst.models",
                 "the blend of the tree at %p cannot be drawn under the %s walk: %s (the tree's %u nodes, the samples' "
                 "%u, %u and %u)",
                 reinterpret_cast<const void*>(static_cast<uintptr_t>(base.root)), w == 0 ? "static" : "motion",
                 bound ? sl_result_string(r) : "a sample is not bound", node_count, nodes[0], nodes[1], nodes[2]);
#if defined(__DREAMCAST__)
        release_temp_samples();
        return nullptr;
#else
        if (r == SL_ERROR_OUT_OF_MEMORY)
            return nullptr;
#endif
    } else {
        ++s.counts.shape_morphs;
        sl_ninja_morph_counts moved{};
        moved.struct_size = sizeof moved;
        if (sl_ninja_morph_get_counts(made.morph, &moved) == SL_OK) {
            s.counts.shape_unmatched_nodes += moved.unmatched_nodes;
            s.counts.shape_spread_vertices += moved.spread_vertices;
            s.counts.shape_weight_changes += moved.weight_changes;
        }
#if defined(__DREAMCAST__)
        release_temp_samples();
#endif
    }
    if (morphs.size() >= shape_morphs_kept) {
        auto oldest = std::min_element(morphs.begin(), morphs.end(),
                                       [](const ShapeMorph& a, const ShapeMorph& b) { return a.used < b.used; });
        sl_ninja_morph_destroy(oldest->morph);
        morphs.erase(oldest);
    }
    morphs.push_back(made);
    return made.morph;
}

// Reads the entry of the bytes hashed to hash, size bytes long. The unit, or NULL for a miss (no entry, or no file
// system, as in a test that runs a relocator alone) or a failure.
Unit* read_unit(State& s, uint64_t hash, uint32_t size, bool& missed) {
    missed = false;
    const std::string path = "game:" + model_entry_path(hash);
    sl_file file{};
    const sl_result opened = sl_fs_open(path.c_str(), 0, &file);
    if (opened == SL_ERROR_NOT_FOUND || opened == SL_ERROR_NOT_INITIALIZED) {
        missed = true;
        return nullptr;
    }
    if (opened != SL_OK) {
        ++s.counts.failures;
        SL_ERROR("preburst.models", "%s cannot be opened: %s", path.c_str(), sl_result_string(opened));
        return nullptr;
    }
    uint64_t length = 0;
    sl_result r = sl_fs_size(file, &length);
#if defined(__DREAMCAST__)
    // Stream PBMS model entries directly from the package one model at a time on Dreamcast so large model stores
    // (1-7 MiB) never require 2-3x whole-file copies in host RAM simultaneously.
    constexpr size_t pbms_header_size = 40;
    constexpr size_t pbms_unit_size = 28;
    constexpr size_t pbms_compile_size = 24;
    constexpr size_t pbms_node_size = 8;
    constexpr size_t pbms_model_size = 16;
    uint8_t hdr[pbms_header_size] = {};
    size_t got = 0;
    if (r == SL_OK) {
        if (length < pbms_header_size) {
            sl_fs_close(file);
            ++s.counts.failures;
            SL_ERROR("preburst.models", "%s is not a model store: too short", path.c_str());
            return nullptr;
        }
        r = sl_fs_read(file, 0, hdr, pbms_header_size, &got);
    }
    if (r != SL_OK || got != pbms_header_size) {
        sl_fs_close(file);
        ++s.counts.failures;
        SL_ERROR("preburst.models", "%s cannot be read: %s", path.c_str(),
                 r != SL_OK ? sl_result_string(r) : "it is shorter than its size");
        return nullptr;
    }
    if (std::memcmp(hdr, "PBMS", 4) != 0 || sl_load_le32(hdr + 4) != model_store_version ||
        sl_load_le32(hdr + 32) != length || sl_load_le32(hdr + 36) != 0) {
        sl_fs_close(file);
        ++s.counts.failures;
        SL_ERROR("preburst.models", "%s is not a valid model store", path.c_str());
        return nullptr;
    }
    const uint32_t compile_ver = sl_load_le32(hdr + 8);
    const uint32_t ptr_size = sl_load_le32(hdr + 12);
    const uint64_t n_units = sl_load_le32(hdr + 16);
    const uint64_t n_compiles = sl_load_le32(hdr + 20);
    const uint64_t n_nodes = sl_load_le32(hdr + 24);
    const uint64_t n_models = sl_load_le32(hdr + 28);
    const uint64_t tables = pbms_header_size + n_units * pbms_unit_size + n_compiles * pbms_compile_size +
                            n_nodes * pbms_node_size + n_models * pbms_model_size;
    if (compile_ver != sl_ninja_compile_version() || ptr_size != sizeof(void*) || n_units != 1 || tables > length) {
        sl_fs_close(file);
        ++s.counts.failures;
        SL_ERROR("preburst.models", "%s is refused: header/table mismatch", path.c_str());
        return nullptr;
    }
    const size_t table_len = static_cast<size_t>(tables - pbms_header_size);
    uint8_t* table_raw = table_len > 0 ? static_cast<uint8_t*>(std::malloc(table_len)) : nullptr;
    if (table_len > 0 && table_raw == nullptr) {
        sl_fs_close(file);
        ++s.counts.failures;
        SL_ERROR("preburst.models", "%s tables out of memory (%u bytes)", path.c_str(), (unsigned)table_len);
        return nullptr;
    }
    got = 0;
    r = table_len > 0 ? sl_fs_read(file, pbms_header_size, table_raw, table_len, &got) : SL_OK;
    if (r != SL_OK || got != table_len) {
        std::free(table_raw);
        sl_fs_close(file);
        ++s.counts.failures;
        SL_ERROR("preburst.models", "%s tables cannot be read", path.c_str());
        return nullptr;
    }
    auto get64 = [](const uint8_t* p) -> uint64_t { return sl_load_le32(p) | (uint64_t{sl_load_le32(p + 4)} << 32); };
    const uint8_t* p = table_raw;
    const uint64_t u_hash = get64(p);
    const uint32_t u_size = sl_load_le32(p + 8);
    const uint32_t u_first_compile = sl_load_le32(p + 16);
    const uint32_t u_compile_count = sl_load_le32(p + 20);
    const sl_draw_class u_cls = static_cast<sl_draw_class>(sl_load_le32(p + 24));
    p += pbms_unit_size;
    if (u_hash != hash || u_size != size || u_first_compile > n_compiles ||
        u_compile_count > n_compiles - u_first_compile || u_cls > SL_DRAW_CLASS_HUD) {
        std::free(table_raw);
        sl_fs_close(file);
        ++s.counts.failures;
        SL_ERROR("preburst.models", "%s is refused: unit mismatch", path.c_str());
        return nullptr;
    }
    const uint8_t* compiles_ptr = p;
    const uint8_t* nodes_ptr = compiles_ptr + n_compiles * pbms_compile_size;
    const uint8_t* models_ptr = nodes_ptr + n_nodes * pbms_node_size;

    auto unit = std::make_unique<Unit>();
    unit->hash = hash;
    unit->size = size;
    unit->cls = u_cls;
    unit->entry_bytes = length;
    unit->lazy = true;
    unit->model_locs.reserve(static_cast<size_t>(n_models));
    unit->models.assign(static_cast<size_t>(n_models), nullptr);
    unit->model_last_tick.assign(static_cast<size_t>(n_models), 0u);
    for (uint64_t i = 0; i < n_models; ++i) {
        const uint8_t* mp = models_ptr + i * pbms_model_size;
        const uint64_t at = sl_load_le32(mp + 8);
        const uint64_t mbytes = sl_load_le32(mp + 12);
        if (at < tables || at > length || mbytes > length - at) {
            std::free(table_raw);
            sl_fs_close(file);
            ++s.counts.failures;
            return nullptr;
        }
        unit->model_locs.emplace_back(static_cast<uint32_t>(at), static_cast<uint32_t>(mbytes));
    }
    sl_fs_close(file);
    // Exact-size two-pass flat packing eliminates thousands of tiny per-Compile std::vector heap allocations.
    size_t total_nodes = 0;
    size_t total_inner = 0;
    for (uint32_t i = 0; i < u_compile_count; ++i) {
        const uint8_t* cp = compiles_ptr + size_t{u_first_compile + i} * pbms_compile_size;
        const uint32_t c_host = sl_load_le32(cp + 0);
        const bool c_tree = static_cast<ModelWalk>(sl_load_le32(cp + 4)) != ModelWalk::model;
        const uint32_t c_first_node = sl_load_le32(cp + 16);
        const uint32_t c_node_count = sl_load_le32(cp + 20);
        for (uint32_t n = 0; n < c_node_count; ++n) {
            const uint8_t* np = nodes_ptr + size_t{c_first_node + n} * pbms_node_size;
            const uint32_t n_obj = sl_load_le32(np + 0);
            const uint32_t n_mod = sl_load_le32(np + 4);
            if (n_mod != no_offset)
                ++total_nodes;
            if (c_tree && n_obj != no_offset && n_obj != c_host)
                ++total_inner;
        }
    }
    unit->compiles.reserve(u_compile_count);
    unit->flat_nodes.reserve(total_nodes);
    unit->flat_inner.reserve(total_inner);
    for (uint32_t i = 0; i < u_compile_count; ++i) {
        const uint8_t* cp = compiles_ptr + size_t{u_first_compile + i} * pbms_compile_size;
        const uint32_t c_host = sl_load_le32(cp + 0);
        const ModelWalk c_walk = static_cast<ModelWalk>(sl_load_le32(cp + 4));
        const ModelFormat c_fmt = static_cast<ModelFormat>(sl_load_le32(cp + 8));
        const uint32_t c_model = sl_load_le32(cp + 12);
        const uint32_t c_first_node = sl_load_le32(cp + 16);
        const uint32_t c_node_count = sl_load_le32(cp + 20);
        const uint32_t first_node = static_cast<uint32_t>(unit->flat_nodes.size());
        const uint32_t first_inner = static_cast<uint32_t>(unit->flat_inner.size());
        const bool is_tree = c_walk != ModelWalk::model;
        for (uint32_t n = 0; n < c_node_count; ++n) {
            const uint8_t* np = nodes_ptr + size_t{c_first_node + n} * pbms_node_size;
            const uint32_t n_obj = sl_load_le32(np + 0);
            const uint32_t n_mod = sl_load_le32(np + 4);
            if (n_mod != no_offset)
                unit->flat_nodes.emplace_back(n_mod, n);
            if (is_tree && n_obj != no_offset && n_obj != c_host)
                unit->flat_inner.push_back(n_obj);
        }
        Compile compile{};
        compile.root = c_host;
        compile.first_node = first_node;
        compile.first_inner = first_inner;
        compile.model = static_cast<uint16_t>(c_model);
        compile.node_count = static_cast<uint16_t>(unit->flat_nodes.size() - first_node);
        compile.inner_count = static_cast<uint16_t>(unit->flat_inner.size() - first_inner);
        compile.walk_raw = c_walk == ModelWalk::tree_motion ? 1u : c_walk == ModelWalk::model ? 2u : 0u;
        compile.flags = static_cast<uint8_t>((is_tree ? 1u : 0u) | (c_fmt == ModelFormat::ginja ? 2u : 0u));
        unit->compiles.push_back(compile);
    }
    std::free(table_raw);
    ++s.counts.reads;
    Unit* kept = unit.get();
    s.units.emplace(hash, std::move(unit));
    return kept;
#else
    Bytes bytes;
    size_t got = 0;
    if (r == SL_OK) {
        bytes.resize(static_cast<size_t>(length));
        r = sl_fs_read(file, 0, bytes.data(), bytes.size(), &got);
    }
    sl_fs_close(file);
    if (r != SL_OK || got != bytes.size()) {
        ++s.counts.failures;
        SL_ERROR("preburst.models", "%s cannot be read: %s", path.c_str(),
                 r != SL_OK ? sl_result_string(r) : "it is shorter than its size");
        return nullptr;
    }
    ModelStore store;
    std::string error;
    if (!read_model_store(bytes.data(), bytes.size(), store, error)) {
        ++s.counts.failures;
        SL_ERROR("preburst.models", "%s is not a store of models: %s", path.c_str(), error.c_str());
        return nullptr;
    }
    const char* refused = nullptr;
    if (store.compile_version != sl_ninja_compile_version())
        refused = "it was compiled by another version of the Ninja kit: import again";
    else if (store.pointer_size != sizeof(void*))
        refused = "its offsets are for a host of other pointers";
    else if (store.units.size() != 1 || store.units[0].hash != hash || store.units[0].size != size)
        refused = "it is not the entry of one unit of these bytes";
    if (refused == nullptr) {
        const StoredUnit& stored = store.units[0];
        for (uint32_t i = 0; i < stored.compile_count && refused == nullptr; ++i) {
            const StoredCompile& c = store.compiles[stored.first_compile + i];
            if (c.host >= size)
                refused = "a root lies past the unit's bytes";
            for (uint32_t n = 0; n < c.node_count && refused == nullptr; ++n) {
                const StoredNode& node = store.nodes[c.first_node + n];
                if (node.model != no_offset && node.model >= size)
                    refused = "a node's model lies past the unit's bytes";
                else if (node.object != no_offset && node.object >= size)
                    refused = "a node lies past the unit's bytes";
            }
        }
    }
    if (refused != nullptr) {
        ++s.counts.failures;
        SL_ERROR("preburst.models", "%s is refused: %s", path.c_str(), refused);
        return nullptr;
    }

    auto unit = std::make_unique<Unit>();
    unit->hash = hash;
    unit->size = size;
    unit->cls = store.units[0].cls;
    unit->entry_bytes = bytes.size();
    Bytes().swap(bytes);
    const uint64_t live_before = sl_mem_stats().bytes_live;
    unit->models.reserve(store.models.size());
    for (size_t i = 0; i < store.models.size(); ++i) {
        sl_ninja_model* model = nullptr;
        const sl_result read = sl_ninja_model_read(store.models[i].bytes.data(), store.models[i].bytes.size(), &model);
        if (read != SL_OK) {
            ++s.counts.failures;
            SL_ERROR("preburst.models", "model %zu of %s cannot be read: %s", i, path.c_str(), sl_result_string(read));
            for (sl_ninja_model* made : unit->models)
                sl_ninja_model_release(made);
            return nullptr;
        }
        sl_ninja_model_counts counts{};
        if (sl_ninja_model_get_counts(model, &counts) == SL_OK) {
            unit->sections += counts.sections;
            unit->vertices += counts.vertices;
        }
        unit->models.push_back(model);
        Bytes().swap(store.models[i].bytes);
    }
    const uint64_t live_after = sl_mem_stats().bytes_live;
    unit->model_bytes = live_after > live_before ? live_after - live_before : 0;
    const StoredUnit& stored = store.units[0];
    unit->compiles.reserve(stored.compile_count);
    for (uint32_t i = 0; i < stored.compile_count; ++i) {
        const StoredCompile& c = store.compiles[stored.first_compile + i];
        Compile compile{c.host,
                        c.walk == ModelWalk::tree_motion ? SL_NINJA_COMPILE_MOTION
                        : c.walk == ModelWalk::model     ? SL_NINJA_COMPILE_MODEL
                                                         : 0u,
                        c.walk != ModelWalk::model,
                        c.format == ModelFormat::ginja,
                        c.model,
                        {},
                        {}};
        for (uint32_t n = 0; n < c.node_count; ++n) {
            const StoredNode& node = store.nodes[c.first_node + n];
            if (node.model != no_offset)
                compile.nodes.emplace_back(node.model, n);
            if (compile.tree && node.object != no_offset && node.object != c.host)
                compile.inner.push_back(node.object);
        }
        unit->compiles.push_back(std::move(compile));
    }
    ++s.counts.reads;
    Unit* kept = unit.get();
    s.units.emplace(hash, std::move(unit));
    return kept;
#endif
}

// Binds each of the unit's compiles at the block at data.
void bind(State& s, Unit& unit, uintptr_t data, preburst_models_relocator_counts& counts) {
#if defined(__DREAMCAST__)
    if (unit.lazy) {
        ++unit.block_refs;
        return;
    }
#endif
    std::vector<sl_ninja_binding_node> nodes;
    std::vector<uint64_t> inner;
    for (const Compile& c : unit.compiles) {
        nodes.clear();
#if defined(__DREAMCAST__)
        for (uint32_t k = 0; k < c.node_count; ++k) {
            const auto& [model, index] = unit.flat_nodes[c.first_node + k];
            nodes.push_back(sl_ninja_binding_node{uint64_t{data} + model, index, 0});
        }
        inner.clear();
        for (uint32_t k = 0; k < c.inner_count; ++k)
            inner.push_back(uint64_t{data} + unit.flat_inner[c.first_inner + k]);
#else
        for (const auto& [model, index] : c.nodes)
            nodes.push_back(sl_ninja_binding_node{uint64_t{data} + model, index, 0});
        inner.clear();
        for (uint32_t object : c.inner)
            inner.push_back(uint64_t{data} + object);
#endif
        sl_ninja_binding_desc desc{};
#if defined(__DREAMCAST__)
        desc.walk = c.walk();
#else
        desc.walk = c.walk;
#endif
        desc.root = uint64_t{data} + c.root;
        desc.model = unit.models[c.model];
        desc.nodes = nodes.empty() ? nullptr : nodes.data();
        desc.node_count = static_cast<uint32_t>(nodes.size());
#if defined(__DREAMCAST__)
        desc.user = dc_pack_user(&unit, c.model);
#else
        desc.user = &unit;
#endif
        desc.inner = inner.empty() ? nullptr : inner.data();
        desc.inner_count = static_cast<uint32_t>(inner.size());
        const sl_result r = sl_ninja_bindings_bind(s.table, &desc, nullptr);
        if (r != SL_OK) {
            ++s.counts.failures;
            SL_ERROR("preburst.models", "the root at offset 0x%x of %016" PRIx64 " cannot be bound: %s", c.root,
                     unit.hash, sl_result_string(r));
            continue;
        }
        ++unit.refs;
        ++s.counts.class_bindings[unit.cls];
#if defined(__DREAMCAST__)
        ++(c.is_tree() ? counts.trees : counts.models);
#else
        ++(c.tree ? counts.trees : counts.models);
#endif
    }
}

#if defined(__DREAMCAST__)
uint32_t dc_free_ram_bytes() {
    const struct mallinfo mi = mallinfo();
    const uintptr_t brk = reinterpret_cast<uintptr_t>(sbrk(0));
    const uintptr_t mem_top = _arch_mem_top > (64u << 10) ? (_arch_mem_top - (64u << 10)) : 0x8cfef000u;
    const uint32_t unmapped = brk < mem_top ? static_cast<uint32_t>(mem_top - brk) : 0u;
    return static_cast<uint32_t>(mi.fordblks) + unmapped;
}

bool lazy_model_pinned(const State& s, const sl_ninja_model* model) {
    if (model == nullptr)
        return false;
    for (const auto& [root, sh] : s.shapes) {
        if (sh.bases[0] == model || sh.bases[1] == model)
            return true;
    }
    for (const auto& [motion, list] : s.shape_motions) {
        for (const ShapeMotion& m : list) {
            if (m.base == model)
                return true;
        }
    }
    return false;
}

void evict_lazy_models_locked(State& s, uint64_t target_bytes, size_t min_keep, Unit* protect_unit,
                              uint32_t protect_idx, bool force_recent) {
    constexpr uint32_t low_ram_threshold = 192u << 10;
    constexpr size_t max_lazy_count = 320u;
    int evicted = 0;
    const int max_evict = force_recent ? 12 : 48;
    const uint8_t cur_f = static_cast<uint8_t>(s.frame_id) ? static_cast<uint8_t>(s.frame_id) : 1u;
    while (evicted < max_evict && s.lazy_lru.size() > min_keep &&
           (s.lazy_bytes > target_bytes || s.lazy_lru.size() > max_lazy_count ||
            dc_free_ram_bytes() < low_ram_threshold)) {
        size_t victim = s.lazy_lru.size();
        uint8_t max_age_diff = 0u;
        for (size_t i = 0; i < s.lazy_lru.size(); ++i) {
            const State::LazyEntry& e = s.lazy_lru[i];
            if (e.unit == protect_unit && e.model_idx == protect_idx)
                continue;
            // Track exact per-model last-hit frame so actively rendered room chunks never evict mid-frame
            // (evicting a current-frame model leaks uncollected pending_ mesh slots and thrashes GD-ROM).
            const uint8_t last_f =
                (e.model_idx < e.unit->model_last_tick.size() && e.unit->model_last_tick[e.model_idx] != 0)
                    ? e.unit->model_last_tick[e.model_idx]
                    : e.loaded_tick;
            const uint8_t diff = static_cast<uint8_t>(cur_f - last_f);
            if (diff == 0u)
                continue;
            if (!force_recent && diff < 4u)
                continue;
            sl_ninja_model* m = e.unit->models[e.model_idx];
            if (lazy_model_pinned(s, m))
                continue;
            if (diff > max_age_diff) {
                max_age_diff = diff;
                victim = i;
            }
        }
        if (victim == s.lazy_lru.size())
            break;
        const State::LazyEntry e = s.lazy_lru[victim];
        s.lazy_lru.erase(s.lazy_lru.begin() + static_cast<ptrdiff_t>(victim));
        s.lazy_bytes = s.lazy_bytes > e.bytes ? s.lazy_bytes - e.bytes : 0;
        for (const auto& [blk_base, blk] : s.blocks) {
            if (blk.unit != e.unit)
                continue;
            for (const Compile& c : e.unit->compiles) {
                if (c.model == e.model_idx && s.table != nullptr)
                    sl_ninja_bindings_unbind(s.table, blk_base + c.root, 1, unbound_one, &s);
            }
        }
        if (e.unit->models[e.model_idx] != nullptr) {
            sl_ninja_model_release(e.unit->models[e.model_idx]);
            e.unit->models[e.model_idx] = nullptr;
        }
        ++evicted;
    }
}

const sl_ninja_binding* ensure_lazy_bound_locked(State& s, uintptr_t at, uint32_t walk, bool allow_inner,
                                                 bool keep_source) {
    if (s.table == nullptr)
        return nullptr;
    const sl_ninja_binding* existing = sl_ninja_bindings_find(s.table, at, walk);
    if (existing == nullptr && allow_inner && walk != SL_NINJA_COMPILE_MODEL)
        existing = sl_ninja_bindings_find_inner(s.table, at, walk);
    if (existing != nullptr && !keep_source)
        return existing;
    auto bit = s.blocks.upper_bound(at);
    if (bit == s.blocks.begin())
        return existing;
    --bit;
    if (at >= bit->first + bit->second.size)
        return existing;
    Unit* unit = bit->second.unit;
    if (unit == nullptr || !unit->lazy)
        return existing;
    const uintptr_t blk_base = bit->first;
    const uint32_t rel = static_cast<uint32_t>(at - blk_base);
    const Compile* matched = nullptr;
    for (const Compile& c : unit->compiles) {
        if (c.walk() != walk)
            continue;
        if (c.root == rel) {
            matched = &c;
            break;
        }
    }
    if (matched == nullptr && allow_inner && walk != SL_NINJA_COMPILE_MODEL) {
        for (const Compile& c : unit->compiles) {
            if (c.walk() != walk || !c.is_tree() || c.inner_count == 0)
                continue;
            const auto ib = unit->flat_inner.begin() + static_cast<ptrdiff_t>(c.first_inner);
            const auto ie = ib + static_cast<ptrdiff_t>(c.inner_count);
            if (std::find(ib, ie, rel) != ie) {
                matched = &c;
                break;
            }
        }
    }
    if (matched == nullptr || matched->model >= unit->models.size())
        return existing;

    const uint32_t midx = matched->model;
    unit->last_use = s.frame_id;
    if (existing != nullptr) {
        bool has_src = false;
        if (keep_source) {
            for (const State::LazyEntry& e : s.lazy_lru) {
                if (e.unit == unit && e.model_idx == midx) {
                    has_src = e.has_source != 0;
                    break;
                }
            }
        }
        if (!keep_source || has_src)
            return existing;
        // Model was previously loaded without CPU source arrays; unbind and release it so it reloads with source
        // intact.
        if (unit->models[midx] != nullptr && !lazy_model_pinned(s, unit->models[midx])) {
            for (size_t i = 0; i < s.lazy_lru.size(); ++i) {
                if (s.lazy_lru[i].unit == unit && s.lazy_lru[i].model_idx == midx) {
                    s.lazy_bytes = s.lazy_bytes > s.lazy_lru[i].bytes ? s.lazy_bytes - s.lazy_lru[i].bytes : 0;
                    s.lazy_lru.erase(s.lazy_lru.begin() + static_cast<ptrdiff_t>(i));
                    break;
                }
            }
            for (const auto& [b_base, blk] : s.blocks) {
                if (blk.unit != unit)
                    continue;
                for (const Compile& c : unit->compiles) {
                    if (c.model == midx && s.table != nullptr)
                        sl_ninja_bindings_unbind(s.table, b_base + c.root, 1, unbound_one, &s);
                }
            }
            sl_ninja_model_release(unit->models[midx]);
            unit->models[midx] = nullptr;
            existing = nullptr;
        } else {
            return existing;
        }
    }
    if (unit->models[midx] == nullptr) {
        const uint32_t now_ms = static_cast<uint32_t>(sl_time_now_ns() / 1000000ull) | 1u;
        const uint16_t now_s = static_cast<uint16_t>(now_ms / 1000u) | 1u;
        if (midx < unit->model_fail_s.size() && unit->model_fail_s[midx] != 0 &&
            static_cast<uint16_t>(now_s - unit->model_fail_s[midx]) < 3u) {
            return nullptr;
        }
        const size_t free_ram = dc_free_ram_bytes();
        const auto [off, mbytes] = unit->model_locs[midx];
        if (free_ram < (384u << 10))
            sl_memcard_trim_cache();
        // Keep active scene models resident whenever RAM headroom allows; evict genuinely stale models (>= 4 frames
        // unused, e.g. Pioneer 2 or previous rooms) once free RAM drops below 192 KiB or lazy cache exceeds 768 KiB.
        const uint64_t max_lazy_bytes = 768u << 10;
        const uint64_t avail_budget =
            free_ram > (192u << 10) ? (s.lazy_bytes + (free_ram - (192u << 10))) : (256u << 10);
        const uint64_t lazy_budget = std::min(avail_budget, max_lazy_bytes);
        if (free_ram < (192u << 10) || s.lazy_lru.size() > 320 || s.lazy_bytes > max_lazy_bytes)
            evict_lazy_models_locked(s, lazy_budget, 16, unit, midx, false);
        if (dc_free_ram_bytes() < (128u << 10) && (now_ms - s.last_force_evict_ms) >= 100u) {
            s.last_force_evict_ms = now_ms;
            evict_lazy_models_locked(s, 0, 1, unit, midx, true);
        }
        const std::string path = "game:" + model_entry_path(unit->hash);
        sl_file file{};
        if (sl_fs_open(path.c_str(), 0, &file) != SL_OK) {
            ++s.counts.failures;
            return nullptr;
        }
        struct StreamCtx {
            sl_file file;
            uint64_t offset;
            uint64_t remaining;
        };
        auto stream_read = [](void* user, void* dst, size_t want) -> size_t {
            auto* ctx = static_cast<StreamCtx*>(user);
            if (ctx->remaining == 0 || want == 0)
                return 0;
            const size_t chunk = want < ctx->remaining ? want : static_cast<size_t>(ctx->remaining);
            size_t got = 0;
            if (sl_fs_read(ctx->file, ctx->offset, dst, chunk, &got) != SL_OK || got == 0)
                return 0;
            ctx->offset += got;
            ctx->remaining -= got;
            return got;
        };
        sl_ninja_model* model = nullptr;
        sl_result read = SL_ERROR_OUT_OF_MEMORY;
        for (int attempt = 0; attempt < 4; ++attempt) {
            StreamCtx ctx{file, off, mbytes};
            read = sl_ninja_model_read_stream(stream_read, &ctx, mbytes, &model);
            if (read == SL_OK || read != SL_ERROR_OUT_OF_MEMORY)
                break;
            sl_memcard_trim_cache();
            trim_idle(s);
            const size_t before_ev = s.lazy_lru.size();
            evict_lazy_models_locked(s, 0, 1, unit, midx, false);
            if (s.lazy_lru.size() < before_ev)
                continue;
            // Only active-frame models remain (their FixedSink meshes are deferred until next frame's collect);
            // schedule a small eviction batch once and stop instead of re-reading disc in a loop.
            if ((now_ms - s.last_force_evict_ms) >= 100u) {
                s.last_force_evict_ms = now_ms;
                evict_lazy_models_locked(s, 0, 1, unit, midx, true);
            }
            break;
        }
        sl_fs_close(file);
        if (read != SL_OK || model == nullptr) {
            if (unit->model_fail_s.empty())
                unit->model_fail_s.assign(unit->models.size(), 0u);
            if (midx < unit->model_fail_s.size())
                unit->model_fail_s[midx] = now_s;
            ++s.counts.failures;
            SL_ERROR("preburst.models", "lazy model %u of %s cannot be read: %s", midx, path.c_str(),
                     sl_result_string(read));
            return nullptr;
        }
        if (midx < unit->model_fail_s.size())
            unit->model_fail_s[midx] = 0;
        const uint8_t cur_tick8 = static_cast<uint8_t>(s.frame_id) ? static_cast<uint8_t>(s.frame_id) : 1u;
        if (midx < unit->model_last_tick.size())
            unit->model_last_tick[midx] = cur_tick8;
        // Release duplicate chunk CPU source arrays for all normal drawn models (world, sky, water, effects, NPCs,
        // enemies, props, HUD); proportion blends and shape motions request keep_source=true on demand.
        if (!keep_source)
            sl_ninja_model_release_source(model);
        unit->models[midx] = model;
        if (s.lazy_lru.capacity() == 0)
            s.lazy_lru.reserve(256);
        s.lazy_lru.push_back(State::LazyEntry{unit, midx, mbytes, cur_tick8, keep_source ? uint8_t{1} : uint8_t{0}});
        s.lazy_bytes += mbytes;
    }

    const size_t n_nodes = matched->node_count;
    const size_t n_inner = matched->inner_count;
    sl_ninja_binding_node* nodes =
        n_nodes > 0 ? static_cast<sl_ninja_binding_node*>(std::malloc(n_nodes * sizeof(sl_ninja_binding_node)))
                    : nullptr;
    uint64_t* inner = n_inner > 0 ? static_cast<uint64_t*>(std::malloc(n_inner * sizeof(uint64_t))) : nullptr;
    if ((n_nodes > 0 && nodes == nullptr) || (n_inner > 0 && inner == nullptr)) {
        std::free(nodes);
        std::free(inner);
        ++s.counts.failures;
        return nullptr;
    }
    for (size_t i = 0; i < n_nodes; ++i) {
        const auto& fn = unit->flat_nodes[matched->first_node + i];
        nodes[i] = sl_ninja_binding_node{uint64_t{blk_base} + fn.first, fn.second, 0};
    }
    for (size_t i = 0; i < n_inner; ++i)
        inner[i] = uint64_t{blk_base} + unit->flat_inner[matched->first_inner + i];
    sl_ninja_binding_desc desc{};
    desc.walk = matched->walk();
    desc.root = uint64_t{blk_base} + matched->root;
    desc.model = unit->models[midx];
    desc.nodes = nodes;
    desc.node_count = static_cast<uint32_t>(n_nodes);
    desc.user = dc_pack_user(unit, midx);
    desc.inner = inner;
    desc.inner_count = static_cast<uint32_t>(n_inner);
    const sl_ninja_binding* bound = nullptr;
    const sl_result br = sl_ninja_bindings_bind(s.table, &desc, &bound);
    std::free(nodes);
    std::free(inner);
    if (br != SL_OK) {
        ++s.counts.failures;
        return nullptr;
    }
    ++unit->refs;
    ++s.counts.class_bindings[unit->cls];
    return bound;
}
#endif

} // namespace

extern "C" void preburst_models_load(int32_t relocator, const void* data, uint32_t size, const char* name) {
    if (data == nullptr || size == 0 || relocator < 0 || relocator >= PREBURST_RELOCATORS)
        return;
    // A size past the console's memory, which a game's slip could give, is cut where the memory ends.
    if (preburst_heap_owns(data)) {
        const uintptr_t addr = reinterpret_cast<uintptr_t>(data);
        const uintptr_t base = reinterpret_cast<uintptr_t>(sl_dolphin_os_memory_base());
        const uintptr_t end = base + sl_dolphin_os_memory_size();
        if (addr >= base && addr < end) {
            const uint64_t left = end - addr;
            if (size > left)
                size = static_cast<uint32_t>(left);
        }
    }
    const HostScope scope;
    const auto began = std::chrono::steady_clock::now();
    const uint64_t hash = sl_hash_xxh3(data, size, 0);
    const uint64_t hash_ns = elapsed_ns(began);
    State& s = state();
    const std::lock_guard<std::mutex> hold(s.lock);
    preburst_models_relocator_counts& counts = s.counts.relocators[relocator];
    ++counts.files;
    const uintptr_t at = reinterpret_cast<uintptr_t>(data);
    forget(s, at, size);
    trim_idle(s);

    Unit* unit = nullptr;
    bool missed = false;
    if (const auto found = s.units.find(hash); found != s.units.end()) {
        if (found->second->size == size) {
            unit = found->second.get();
            take_from_idle(s, *unit);
            ++s.counts.reused;
        } else {
            ++s.counts.failures;
            SL_ERROR("preburst.models", "%" PRIu32 " bytes hash to %016" PRIx64 ", read for %" PRIu32 " bytes", size,
                     hash, found->second->size);
        }
    } else if (const auto miss = s.misses.find(hash); miss != s.misses.end()) {
        missed = true;
        ++miss->second.count;
    } else if (s.table != nullptr) {
        unit = read_unit(s, hash, size, missed);
        if (missed && s.misses.size() < misses_kept) {
            Miss& listed = s.misses[hash];
            listed = Miss{relocator, size, 1, {}};
            copy_name(listed.name, name);
        }
    }
    if (missed)
        ++counts.misses;

    Block block{size, relocator, hash, unit, {}, false};
    copy_name(block.name, name);
    s.blocks.emplace(at, block);
    if (unit != nullptr) {
        ++counts.found;
        if (unit->compiles.empty())
            ++counts.empty;
        bind(s, *unit, at, counts);
        if (unit->refs == 0 && !unit->idle
#if defined(__DREAMCAST__)
            && unit->block_refs == 0
#endif
        ) {
            unit->idle = true;
            unit->idle_at = s.idle.insert(s.idle.end(), unit);
            s.idle_bytes += unit->entry_bytes;
        }
    }
    trim_idle(s);
    s.counts.hash_ns += hash_ns;
    s.counts.load_ns += elapsed_ns(began);
}

extern "C" void preburst_models_free(const void* block, uint32_t size) {
    State* s = state_now.load(std::memory_order_acquire);
    if (s == nullptr || block == nullptr || size == 0)
        return;
    const HostScope scope;
    const std::lock_guard<std::mutex> hold(s->lock);
    forget(*s, reinterpret_cast<uintptr_t>(block), size);
    trim_idle(*s);
}

extern "C" void preburst_models_drawn(const void* model, int32_t ginja) {
    State* s = state_now.load(std::memory_order_acquire);
    const uint64_t address = reinterpret_cast<uintptr_t>(model);
    if (s != nullptr && sl_ninja_bindings_model_count(s->table, address) != 0)
        return;
    preburst_models_unbound(model, ginja);
}

extern "C" void preburst_models_unbound(const void* model, int32_t ginja) {
    const HostScope scope;
    State& now = state();
    const std::lock_guard<std::mutex> hold(now.lock);
    ++now.counts.unbound_draws;
    const uintptr_t at = reinterpret_cast<uintptr_t>(model);
    if (auto listed = now.unbound.find(at); listed != now.unbound.end()) {
        ++listed->second.count;
        return;
    }
    if (now.unbound.size() >= unbound_kept)
        return;
    Unbound u{1, ginja, -1, 0, 0, preburst_heap_owns(model), {}};
    auto it = now.blocks.upper_bound(at);
    if (it != now.blocks.begin() && (--it)->first + it->second.size > at) {
        u.relocator = it->second.relocator;
        u.hash = it->second.hash;
        u.offset = at - it->first;
        copy_name(u.name, it->second.name);
    } else if (u.console) {
        u.offset = at - reinterpret_cast<uintptr_t>(sl_dolphin_os_memory_base());
    }
    now.unbound.emplace(at, u);
}

extern "C" void preburst_models_place(const void* model, char* place, size_t size) {
    if (place == nullptr || size == 0)
        return;
    State* s = state_now.load(std::memory_order_acquire);
    const uintptr_t at = reinterpret_cast<uintptr_t>(model);
    if (s != nullptr) {
        const std::lock_guard<std::mutex> hold(s->lock);
        auto it = s->blocks.upper_bound(at);
        if (it != s->blocks.begin() && (--it)->first + it->second.size > at) {
            std::snprintf(place, size, "%s %s %016" PRIx64 " +0x%" PRIx64, relocator_names[it->second.relocator],
                          it->second.name[0] != '\0' ? it->second.name : "-", it->second.hash,
                          static_cast<uint64_t>(at - it->first));
            return;
        }
    }
    if (preburst_heap_owns(model))
        std::snprintf(place, size, "no relocated block, at 0x%08" PRIx64,
                      static_cast<uint64_t>(at - reinterpret_cast<uintptr_t>(sl_dolphin_os_memory_base())));
    else
        std::snprintf(place, size, "no relocated block, in the host's memory");
}

namespace {

// Logs a write to the model at model for the open drawing run (preburst_models_keep): the model's values before the
// run's first write to it, and a write in the trial. Under the lock.
void log_kept(State& s, uintptr_t model) {
    for (Kept& k : s.kept) {
        if (k.model == model) {
            k.again = k.again || s.keeping == 2;
            return;
        }
    }
    const auto found = s.written.find(model);
    const bool had = found != s.written.end();
    s.kept.push_back(Kept{model, had, s.keeping == 2, had ? found->second : Written{}});
}

// The values of the model at model, made empty at its first write. Under the lock.
Written& written_of(State& s, uintptr_t model) {
    if (s.keeping != 0 && s.keeper == std::this_thread::get_id())
        log_kept(s, model);
    Written& w = s.written[model];
    s.written_count.store(s.written.size(), std::memory_order_relaxed);
    s.written_low = std::min(s.written_low, model);
    s.written_high = std::max(s.written_high, model);
    s.written_bloom |= written_bloom_mask(model);
    return w;
}

// A sum of a scroll's steps after one more, wrapped as the console's 16-bit coordinates wrap.
int16_t stepped(int16_t sum, int32_t step) {
    return static_cast<int16_t>(static_cast<uint16_t>(static_cast<uint32_t>(sum) + static_cast<uint32_t>(step)));
}

// The bound chunk models whose polygon list is at plist, each once: those of the block plist lies in, or, for a list
// in no block, those of the tests' trees still bound. A bound node's model is an NJS_CNK_MODEL, whose polygon list
// the game's own type gives (preburst_chunk_model_polygon_list). Read once a list, at its first scroll.
std::vector<uintptr_t> models_of_plist(const State& s, uintptr_t plist) {
    std::vector<uintptr_t> models;
    const auto take = [&](uintptr_t model, uint64_t room) {
        const void* list = preburst_chunk_model_polygon_list(reinterpret_cast<const void*>(model), room);
        if (reinterpret_cast<uintptr_t>(list) == plist &&
            std::find(models.begin(), models.end(), model) == models.end())
            models.push_back(model);
    };
    auto it = s.blocks.upper_bound(plist);
    if (it != s.blocks.begin() && (--it)->first + it->second.size > plist) {
        if (it->second.unit != nullptr)
            for (const Compile& c : it->second.unit->compiles) {
#if defined(__DREAMCAST__)
                for (uint32_t k = 0; k < c.node_count; ++k) {
                    const uint32_t offset = it->second.unit->flat_nodes[c.first_node + k].first;
                    if (offset < it->second.size)
                        take(it->first + offset, it->second.size - offset);
                }
#else
                for (const auto& [offset, index] : c.nodes)
                    if (offset < it->second.size)
                        take(it->first + offset, it->second.size - offset);
#endif
            }
        return models;
    }
    for (const uintptr_t model : s.compiled)
        if (sl_ninja_bindings_model_count(s.table, model) != 0)
            take(model, UINT64_MAX);
    return models;
}

// The bytes of the polygon list at list in the host's order, at most room of them, up to and including its end chunk,
// stepping as sl_ninja_chunk_list_size steps in the console's order; 0 for a list that runs past room, or has a chunk
// of a type Ninja does not define or a material or volume chunk of a negative size.
uint64_t host_list_size(uintptr_t list, uint64_t room) {
    uint64_t at = 0;
    for (;;) {
        if (room < 2 || at > room - 2)
            return 0;
        uint16_t head = 0;
        std::memcpy(&head, reinterpret_cast<const void*>(list + at), 2);
        const uint32_t type = head & 0xFFu;
        uint64_t bytes = 0;
        if (type == 0xFFu)
            return at + 2;
        if (type <= 5)
            bytes = 2;
        else if (type == 8 || type == 9)
            bytes = 4;
        else if ((type >= 16 && type <= 31) || (type >= 56 && type <= 58) || (type >= 64 && type <= 75)) {
            if (room < 4 || at > room - 4)
                return 0;
            uint16_t words = 0;
            std::memcpy(&words, reinterpret_cast<const void*>(list + at + 2), 2);
            if (type < 64 && static_cast<int16_t>(words) < 0)
                return 0;
            bytes = 4 + uint64_t{words} * 2;
        } else
            return 0;
        if (bytes > room - at)
            return 0;
        at += bytes;
    }
}

// The bound chunk models' polygon list that holds the byte at at, or the end of s.lists: found among the lists of the
// chunk models bound in the block at lies in, listed at the first store into the block, or for a byte in no block among
// those of `compiled` still bound, as models_of_plist finds a scrolled list's models. Under the lock.
std::map<uintptr_t, List>::iterator list_at(State& s, uintptr_t at) {
    const auto find = [&] {
        auto it = s.lists.upper_bound(at);
        if (it != s.lists.begin() && at < std::prev(it)->second.end)
            return std::prev(it);
        return s.lists.end();
    };
    auto found = find();
    if (found != s.lists.end())
        return found;
    const auto add = [&](uintptr_t model, uintptr_t low, uintptr_t high) {
        const uintptr_t list = reinterpret_cast<uintptr_t>(
            preburst_chunk_model_polygon_list(reinterpret_cast<const void*>(model), high - model));
        if (list < low || list >= high)
            return false;
        const uint64_t bytes = host_list_size(list, high - list);
        if (bytes == 0)
            return false;
        List& l = s.lists[list];
        l.end = list + bytes;
        if (std::find(l.models.begin(), l.models.end(), model) == l.models.end())
            l.models.push_back(model);
        return true;
    };
    auto block = s.blocks.upper_bound(at);
    if (block != s.blocks.begin() && std::prev(block)->first + std::prev(block)->second.size > at) {
        Block& b = std::prev(block)->second;
        const uintptr_t start = std::prev(block)->first;
        if (b.listed || b.unit == nullptr)
            return s.lists.end();
        b.listed = true;
        for (const Compile& c : b.unit->compiles)
#if defined(__DREAMCAST__)
            if (!c.is_ginja()) {
                for (uint32_t k = 0; k < c.node_count; ++k) {
                    const uint32_t offset = b.unit->flat_nodes[c.first_node + k].first;
                    if (offset < b.size)
                        add(start + offset, start, start + b.size);
                }
            }
#else
            if (!c.ginja) {
                for (const auto& [offset, index] : c.nodes)
                    if (offset < b.size)
                        add(start + offset, start, start + b.size);
            }
#endif
        return find();
    }
    // A model of no block is read only where its list may hold at, its list starting below at by less than a list
    // can span: a model whose list is not yet set may point anywhere.
    bool more = false;
    const uintptr_t span = uintptr_t{1} << 24;
    for (const uintptr_t model : s.compiled) {
        if (s.compiled_listed.count(model) != 0 || sl_ninja_bindings_model_count(s.table, model) == 0)
            continue;
        const uintptr_t list = reinterpret_cast<uintptr_t>(
            preburst_chunk_model_polygon_list(reinterpret_cast<const void*>(model), UINT64_MAX));
        if (list == 0 || list > at || at - list >= span)
            continue;
        if (add(model, list, list + span)) {
            s.compiled_listed.insert(model);
            more = true;
        }
    }
    return more ? find() : s.lists.end();
}

// The byte of the model at at, the console's byte of the list at that offset: the host's 16-bit word holds the even
// offset's byte high and the odd one's low.
uint8_t own_byte(uintptr_t at) {
    uint16_t word = 0;
    std::memcpy(&word, reinterpret_cast<const void*>(at & ~uintptr_t{1}), 2);
    return static_cast<uint8_t>((at & 1u) == 0 ? word >> 8 : word & 0xFFu);
}

// A store of the console's bytes[0..n) at at, into a bound chunk model's polygon list: kept as each model's values.
void store_bytes(const void* at, const uint8_t* bytes, uint32_t n) {
    if (at == nullptr)
        return;
    const HostScope scope;
    State& s = state();
    const std::lock_guard<std::mutex> hold(s.lock);
    const uintptr_t a = reinterpret_cast<uintptr_t>(at);
    const auto list = list_at(s, a);
    if (list == s.lists.end() || n > list->second.end - a) {
        ++s.counts.unresolved_list_bytes;
        return;
    }
    ++s.counts.list_stores;
    const uint32_t offset = static_cast<uint32_t>(a - list->first);
    for (const uintptr_t model : list->second.models) {
        const auto found = s.written.find(model);
        bool changes = false;
        for (uint32_t k = 0; k < n && !changes; ++k) {
            uint8_t now = own_byte(a + k);
            if (found != s.written.end()) {
                const auto kept = found->second.bytes.find(offset + k);
                if (kept != found->second.bytes.end())
                    now = kept->second;
            }
            changes = now != bytes[k];
        }
        if (!changes)
            continue;
        Written& w = written_of(s, model);
        for (uint32_t k = 0; k < n; ++k) {
            if (bytes[k] == own_byte(a + k))
                w.bytes.erase(offset + k);
            else
                w.bytes[offset + k] = bytes[k];
        }
        if (w == Written{}) {
            s.written.erase(model);
            s.written_count.store(s.written.size(), std::memory_order_relaxed);
        }
    }
}

// A load of the console's bytes at at into out[0..n): a bound chunk model's polygon list's as the game last stored
// them, else the model's own.
void load_bytes(const void* at, uint8_t* out, uint32_t n) {
    std::memset(out, 0, n);
    if (at == nullptr)
        return;
    const HostScope scope;
    State& s = state();
    const std::lock_guard<std::mutex> hold(s.lock);
    const uintptr_t a = reinterpret_cast<uintptr_t>(at);
    for (uint32_t k = 0; k < n; ++k)
        out[k] = own_byte(a + k);
    const auto list = list_at(s, a);
    if (list == s.lists.end() || n > list->second.end - a) {
        ++s.counts.unresolved_list_bytes;
        return;
    }
    const auto found = s.written.find(list->second.models.front());
    if (found == s.written.end())
        return;
    const uint32_t offset = static_cast<uint32_t>(a - list->first);
    for (uint32_t k = 0; k < n; ++k) {
        const auto kept = found->second.bytes.find(offset + k);
        if (kept != found->second.bytes.end())
            out[k] = kept->second;
    }
}

} // namespace

extern "C" void preburst_models_plist_scrolled(const void* plist, int32_t ds, int32_t dt, uint32_t texture) {
    if (plist == nullptr)
        return;
    const HostScope scope;
    State& s = state();
    const std::lock_guard<std::mutex> hold(s.lock);
    const uintptr_t at = reinterpret_cast<uintptr_t>(plist);
    auto known = s.plists.find(at);
    if (known == s.plists.end()) {
        std::vector<uintptr_t> models = models_of_plist(s, at);
        if (models.empty()) {
            ++s.counts.unresolved_writes;
            return;
        }
        known = s.plists.emplace(at, std::move(models)).first;
    }
    const uint16_t index = static_cast<uint16_t>(texture & 0x1FFFu);
    for (const uintptr_t model : known->second) {
        Written& w = written_of(s, model);
        auto scroll = std::find_if(w.scrolls.begin(), w.scrolls.end(),
                                   [&](const Written::Scroll& x) { return x.texture == index; });
        if (scroll == w.scrolls.end())
            scroll = w.scrolls.insert(w.scrolls.end(), Written::Scroll{index, 0, 0});
        scroll->s = stepped(scroll->s, ds);
        scroll->t = stepped(scroll->t, dt);
        scroll->unclamp = true;
    }
}

extern "C" void preburst_models_ginja_scrolled(const void* model, int32_t du, int32_t dv, uint32_t repeat_lists) {
    if (model == nullptr)
        return;
    const HostScope scope;
    State& s = state();
    const std::lock_guard<std::mutex> hold(s.lock);
    Written& w = written_of(s, reinterpret_cast<uintptr_t>(model));
    w.s = stepped(w.s, du);
    w.t = stepped(w.t, dv);
    w.scrolled = true;
    w.repeats |= static_cast<uint8_t>(repeat_lists & 3u);
}

extern "C" void preburst_models_ginja_slot(const void* model, uint32_t lists, uint32_t slot) {
    if (model == nullptr || (lists & 3u) == 0)
        return;
    const HostScope scope;
    State& s = state();
    const std::lock_guard<std::mutex> hold(s.lock);
    Written& w = written_of(s, reinterpret_cast<uintptr_t>(model));
    w.slotted |= static_cast<uint8_t>(lists & 3u);
    w.slot = slot & 0x1FFFu;
    preburst_model_check_written(model); // the game's write of the parameters follows, which no draw reads
}

extern "C" void preburst_models_buffer_collected(const void* buffer, const void* model, uint32_t lists, uint32_t arrays,
                                                 int32_t first) {
    if (buffer == nullptr || model == nullptr)
        return;
    const HostScope scope;
    State& s = state();
    const std::lock_guard<std::mutex> hold(s.lock);
    std::vector<BufferModel>& models = s.buffers[reinterpret_cast<uintptr_t>(buffer)];
    // The constructor's first model with arrays begins the buffer's list: what a buffer freed at the address held is
    // gone, and a model with no arrays before it moves nothing.
    if (first != 0)
        models.clear();
    if ((lists & 3u) == 0 && arrays == 0)
        return;
    Written& w = written_of(s, reinterpret_cast<uintptr_t>(model));
    w.repeats |= static_cast<uint8_t>(lists & 3u);
    if (arrays != 0) {
        models.push_back(BufferModel{reinterpret_cast<uintptr_t>(model), w.s, w.t});
        ++s.counts.buffer_models;
    }
}

extern "C" void preburst_models_buffer_offset(const void* buffer, int32_t ds, int32_t dt) {
    if (buffer == nullptr)
        return;
    const HostScope scope;
    State& s = state();
    const std::lock_guard<std::mutex> hold(s.lock);
    const auto found = s.buffers.find(reinterpret_cast<uintptr_t>(buffer));
    if (found == s.buffers.end())
        return;
    ++s.counts.buffer_offsets;
    for (const BufferModel& m : found->second) {
        Written& w = written_of(s, m.model);
        w.s = stepped(m.s, ds);
        w.t = stepped(m.t, dt);
        w.scrolled = true;
    }
}

namespace {

// Whether the strips collect_plist_strips_by_texture takes from the list at list, up to end, for texture with matched
// set at its start, are those a uv offset of texture moves in it (the kit's strip_uv_moves after a type 8 chunk of
// that index), and the walk takes taken of them as the console's. The console's walk: a chunk under type 8 is its
// head alone, a texture chunk sets matched by its index, a material chunk is skipped by its size, and a strip chunk
// is taken when matched and of type 0x41, its vertices read three shorts apiece. The kit's: each strip right after a
// type 8 chunk of the index, of type 0x41 or 0x42 and no user words. A taken strip's chunk may end in padding, which
// the console's walk reads as heads of chunks under type 8. nullptr when they are; else why not, and in heads the last
// twelve chunk heads read up to where the walks part.
const char* strips_unfollowed(uintptr_t list, uintptr_t end, uint32_t texture, bool matched, uint32_t taken,
                              std::string& heads) {
    const auto word = [&](uintptr_t at, uint16_t& out) {
        if (at + 2 > end)
            return false;
        std::memcpy(&out, reinterpret_cast<const void*>(at), 2);
        return true;
    };
    uint32_t took = 0;
    bool after = false; // the chunk before was a type 8 texture chunk of the index
    uintptr_t at = list;
    for (;;) {
        uint16_t head = 0;
        if (!word(at, head))
            return "a chunk past the list's end";
        at += 2;
        if (head == 0x00FFu)
            return took == taken ? nullptr : "a count of strips not the console's";
        const uint32_t type = head & 0xFFu;
        char shown[8];
        std::snprintf(shown, sizeof shown, " %04x", head);
        heads += shown;
        if (heads.size() > 12 * 5)
            heads.erase(0, 5);
        const bool follows = after;
        after = false;
        if (type < 8)
            continue;
        uint16_t next = 0;
        if (!word(at, next))
            return "a chunk past the list's end";
        at += 2;
        if (type < 16) {
            matched = (next & 0x1FFFu) == texture;
            after = type == 8 && matched;
            continue;
        }
        const uintptr_t chunk_end = at + 2 * uintptr_t{next};
        if (chunk_end > end)
            return "a chunk past the list's end";
        if (type < 64) {
            at = chunk_end;
            continue;
        }
        uint16_t info = 0;
        if (!word(at, info))
            return "a chunk past the list's end";
        const bool takes = matched && type == 0x41;
        const bool moves = follows && (type == 0x41 || type == 0x42) && (info >> 14) == 0;
        if (takes && !follows)
            return "a type 0x41 strip of the texture that follows no type 8 chunk of it";
        if (takes && !moves)
            return "a type 0x41 strip of the texture with user words";
        if (moves && !takes)
            return "a type 0x42 strip right after the texture, which the console does not take";
        if (!takes) {
            at = chunk_end;
            continue;
        }
        ++took;
        // The console's walk goes on after the last vertex: the strip must end there, as the kit reads it.
        at += 2;
        for (uint32_t i = 0, n = info & 0x3FFFu; i < n; ++i) {
            uint16_t count = 0;
            if (!word(at, count))
                return "a strip past the list's end";
            at += 2;
            const int32_t len = static_cast<int16_t>(count) < 0 ? -static_cast<int32_t>(static_cast<int16_t>(count))
                                                                : static_cast<int32_t>(count);
            at += 6 * uintptr_t(len);
        }
        if (at > chunk_end)
            return "a strip the console walks past its end";
        // The chunk's padding after the last vertex, which the console's walk reads as heads alone and the kit skips.
        for (; at < chunk_end; at += 2) {
            uint16_t pad = 0;
            if (!word(at, pad) || (pad & 0xFFu) >= 8)
                return "a strip's padding the console reads as a chunk";
        }
    }
}

} // namespace

extern "C" int preburst_models_reclaim_ram(void*) {
#if defined(__DREAMCAST__)
    const HostScope scope;
    sl_memcard_trim_cache();
    State& s = state();
    std::unique_lock<std::mutex> hold(s.lock, std::try_to_lock);
    if (!hold.owns_lock())
        return 0;
    const size_t idle_before = s.idle.size();
    trim_idle(s);
    const size_t before = s.lazy_lru.size();
    // Evict stale models from previous screens/rooms first; because Renderer destroys unreferenced meshes
    // synchronously on sl_mesh_release(), this reclaims FixedSink vertex/normal/index RAM immediately for retries.
    evict_lazy_models_locked(s, 0, 0, nullptr, 0, false);
    evict_lazy_models_locked(s, 0, 0, nullptr, 0, false);
    if (s.lazy_lru.size() == before) {
        evict_lazy_models_locked(s, 0, 0, nullptr, 0, true);
        evict_lazy_models_locked(s, 0, 0, nullptr, 0, true);
    }
    const bool reclaimed = (s.idle.size() < idle_before) || (s.lazy_lru.size() < before);
    if (reclaimed) {
        for (const auto& [hash, unit] : s.units) {
            (void)hash;
            if (unit != nullptr)
                std::fill(unit->model_fail_s.begin(), unit->model_fail_s.end(), 0u);
        }
    }
    return reclaimed ? 1 : 0;
#else
    return 0;
#endif
}

extern "C" void preburst_models_strips_collected(const void* pair, const void* plist, uint32_t texture, int32_t matched,
                                                 uint32_t taken, int32_t first) {
    if (pair == nullptr || plist == nullptr)
        return;
    const HostScope scope;
    State& s = state();
    const std::lock_guard<std::mutex> hold(s.lock);
    std::vector<PairModel>& models = s.pairs[reinterpret_cast<uintptr_t>(pair)];
    // The constructor's first list with strips begins the pair's list: what a pair freed at the address held is gone.
    if (first != 0)
        models.clear();
    if (taken == 0)
        return;
    const uintptr_t at = reinterpret_cast<uintptr_t>(plist);
    const auto list = list_at(s, at);
    if (list == s.lists.end() || list->first != at) {
        ++s.counts.unresolved_writes;
        return;
    }
    std::string heads;
    const char* why = texture > 0x1FFFu ? "a texture past 0x1FFF"
                                        : strips_unfollowed(at, list->second.end, texture, matched != 0, taken, heads);
    if (why != nullptr) {
        ++s.counts.pair_unfollowed;
        if (s.pair_logged.insert(at).second)
            SL_WARN("preburst.models",
                    "a StripBufferPair collected %u strips of texture %u (matched %d at its start) from the polygon "
                    "list at %p that a uv offset does not move as the pair's scrolls do: %s (heads%s); its strips draw "
                    "unmoved",
                    taken, texture, matched != 0, plist, why, heads.c_str());
        return;
    }
    ++s.counts.pair_lists;
    const uint16_t index = static_cast<uint16_t>(texture);
    for (const uintptr_t model : list->second.models) {
        PairModel m{model, index, 0, 0};
        const auto w = s.written.find(model);
        if (w != s.written.end())
            for (const Written::Scroll& x : w->second.scrolls)
                if (x.texture == index) {
                    m.s = x.s;
                    m.t = x.t;
                }
        models.push_back(m);
    }
}

extern "C" void preburst_models_strips_offset(const void* pair, int32_t ds, int32_t dt) {
    if (pair == nullptr)
        return;
    const HostScope scope;
    State& s = state();
    const std::lock_guard<std::mutex> hold(s.lock);
    const auto found = s.pairs.find(reinterpret_cast<uintptr_t>(pair));
    if (found == s.pairs.end() || found->second.empty())
        return;
    ++s.counts.pair_scrolls;
    for (const PairModel& m : found->second) {
        Written& w = written_of(s, m.model);
        auto scroll = std::find_if(w.scrolls.begin(), w.scrolls.end(),
                                   [&](const Written::Scroll& x) { return x.texture == m.texture; });
        if (scroll == w.scrolls.end())
            scroll = w.scrolls.insert(w.scrolls.end(), Written::Scroll{m.texture, 0, 0});
        scroll->s = stepped(m.s, ds);
        scroll->t = stepped(m.t, dt);
    }
}

extern "C" void preburst_models_store8(const void* at, uint8_t value) { store_bytes(at, &value, 1); }

extern "C" void preburst_models_store16(const void* at, uint16_t value) {
    const uint8_t bytes[2] = {static_cast<uint8_t>(value >> 8), static_cast<uint8_t>(value)};
    store_bytes(at, bytes, 2);
}

extern "C" void preburst_models_store32(const void* at, uint32_t value) {
    const uint8_t bytes[4] = {static_cast<uint8_t>(value >> 24), static_cast<uint8_t>(value >> 16),
                              static_cast<uint8_t>(value >> 8), static_cast<uint8_t>(value)};
    store_bytes(at, bytes, 4);
}

extern "C" uint8_t preburst_models_load8(const void* at) {
    uint8_t byte = 0;
    load_bytes(at, &byte, 1);
    return byte;
}

extern "C" uint16_t preburst_models_load16(const void* at) {
    uint8_t bytes[2] = {};
    load_bytes(at, bytes, 2);
    return static_cast<uint16_t>(bytes[0] << 8 | bytes[1]);
}

extern "C" uint32_t preburst_models_load32(const void* at) {
    uint8_t bytes[4] = {};
    load_bytes(at, bytes, 4);
    return uint32_t{bytes[0]} << 24 | uint32_t{bytes[1]} << 16 | uint32_t{bytes[2]} << 8 | bytes[3];
}

extern "C" void preburst_models_keep(void) {
    const HostScope scope;
    State& s = state();
    const std::lock_guard<std::mutex> hold(s.lock);
    s.kept.clear();
    s.keeping = 1;
    s.keeper = std::this_thread::get_id();
}

extern "C" int preburst_models_changed(void) {
    State* s = state_now.load(std::memory_order_acquire);
    if (s == nullptr)
        return 0;
    const std::lock_guard<std::mutex> hold(s->lock);
    for (const Kept& k : s->kept) {
        const auto found = s->written.find(k.model);
        if (found == s->written.end() ? k.had : !k.had || !(found->second == k.before))
            return 1;
    }
    return 0;
}

extern "C" void preburst_models_again(void) {
    State* s = state_now.load(std::memory_order_acquire);
    if (s == nullptr)
        return;
    const std::lock_guard<std::mutex> hold(s->lock);
    if (s->keeping != 0)
        s->keeping = 2;
}

extern "C" void preburst_models_put_back(void) {
    State* s = state_now.load(std::memory_order_acquire);
    if (s == nullptr)
        return;
    const HostScope scope;
    const std::lock_guard<std::mutex> hold(s->lock);
    for (const Kept& k : s->kept) {
        if (!k.again)
            continue;
        if (k.had)
            s->written[k.model] = k.before;
        else
            s->written.erase(k.model);
    }
    s->written_count.store(s->written.size(), std::memory_order_relaxed);
    s->kept.clear();
    s->keeping = 0;
}

extern "C" int preburst_models_tree_values(const sl_ninja_binding* binding, preburst_models_values* out) {
    *out = preburst_models_values{};
    State* s = state_now.load(std::memory_order_acquire);
    if (s == nullptr || binding == nullptr || s->written_count.load(std::memory_order_relaxed) == 0)
        return 0;
    bool any = false;
    uintptr_t last = 0;
    for (uint32_t i = 0; i < binding->node_count; ++i) {
        // The binding's nodes come in the order of their models' addresses: a model several nodes draw is given once,
        // by its first node, and the kit moves the others with it.
        const uintptr_t model = static_cast<uintptr_t>(binding->nodes[i].model);
        if (model == last || model < s->written_low || model > s->written_high)
            continue;
        last = model;
        const uint64_t bm = written_bloom_mask(model);
        if ((s->written_bloom & bm) != bm)
            continue;
        const auto found = s->written.find(model);
        if (found == s->written.end())
            continue;
        const HostScope scope;
        if (!any) {
            s->uv_offsets.clear();
            s->texture_writes.clear();
            s->list_writes.clear();
            any = true;
        }
        const Written& w = found->second;
        const uint32_t node = binding->nodes[i].index;
        for (const Written::Scroll& x : w.scrolls)
            s->uv_offsets.push_back(
                sl_ninja_uv_offset{node, x.texture, x.s, x.t, x.unclamp ? SL_NINJA_UV_UNCLAMP : 0u});
        if (w.scrolled)
            s->uv_offsets.push_back(sl_ninja_uv_offset{node, 0, w.s, w.t, 0});
        for (uint32_t list = 0; list < 2; ++list) {
            const uint32_t flags = ((w.repeats >> list & 1u) != 0 ? SL_NINJA_TEXTURE_WRITE_REPEAT : 0u) |
                                   ((w.slotted >> list & 1u) != 0 ? SL_NINJA_TEXTURE_WRITE_INDEX : 0u);
            if (flags != 0)
                s->texture_writes.push_back(sl_ninja_texture_write{
                    node, list << 16, flags, (flags & SL_NINJA_TEXTURE_WRITE_INDEX) != 0 ? w.slot : 0u});
        }
        // The bytes stored, an entry for each run of up to 4 offsets.
        for (auto byte = w.bytes.begin(); byte != w.bytes.end();) {
            sl_ninja_list_write e{node, byte->first, {}, 0, {}};
            for (; byte != w.bytes.end() && byte->first - e.offset < 4; ++byte) {
                e.bytes[byte->first - e.offset] = byte->second;
                e.mask = static_cast<uint8_t>(e.mask | 1u << (byte->first - e.offset));
            }
            s->list_writes.push_back(e);
        }
    }
    if (!any)
        return 0;
    out->uv_offsets = s->uv_offsets.empty() ? nullptr : s->uv_offsets.data();
    out->uv_offset_count = static_cast<uint32_t>(s->uv_offsets.size());
    out->texture_writes = s->texture_writes.empty() ? nullptr : s->texture_writes.data();
    out->texture_write_count = static_cast<uint32_t>(s->texture_writes.size());
    out->list_writes = s->list_writes.empty() ? nullptr : s->list_writes.data();
    out->list_write_count = static_cast<uint32_t>(s->list_writes.size());
    return 1;
}

extern "C" void preburst_models_shaped(const void* root, const void* const samples[3], const float weights[3],
                                       const void* const* models, uint32_t count) {
    if (root == nullptr || samples == nullptr || weights == nullptr || models == nullptr || count == 0)
        return;
    const HostScope scope;
    State& s = state();
    const std::lock_guard<std::mutex> hold(s.lock);
    if (s.table == nullptr)
        return;
    const uintptr_t at = reinterpret_cast<uintptr_t>(root);
    const sl_ninja_binding* bases[2] = {sl_ninja_bindings_find(s.table, at, 0),
                                        sl_ninja_bindings_find(s.table, at, SL_NINJA_COMPILE_MOTION)};
#if defined(__DREAMCAST__)
    // Materialize the motion walk with CPU source arrays intact for proportion morphing, and only eagerly materialize
    // static walk 0 for small rigid trees (<= 4 nodes, e.g. Character Creator head/face meshes) so articulated 63-node
    // character bodies do not duplicate a ~200 KiB un-drawn static-walk morph alongside their motion-walk morph.
    bases[1] = ensure_lazy_bound_locked(s, at, SL_NINJA_COMPILE_MOTION, false, true);
    if (bases[1] == nullptr || sl_ninja_model_nodes(bases[1]->model, nullptr) <= 4u)
        bases[0] = ensure_lazy_bound_locked(s, at, 0, false, true);
#endif
    if (bases[0] == nullptr && bases[1] == nullptr) {
        ++s.counts.shape_unbound;
        return;
    }
    ++s.counts.shape_blends;
    Shape& shape = s.shapes[at];
    for (int w = 0; w < 2; ++w) {
        if (bases[w] != nullptr && bases[w]->model != shape.bases[w])
            destroy_morphs(shape.morphs[w]);
        shape.bases[w] = bases[w] != nullptr ? bases[w]->model : nullptr;
        shape.drawn[w] = bases[w] != nullptr ? shape_morph(s, shape, w, *bases[w], samples, models, count) : nullptr;
    }
    std::copy(weights, weights + 3, shape.weights);
    s.shape_count.store(s.shapes.size(), std::memory_order_relaxed);
    // A blended model no node of the tree has moves nothing; one another tree binds too draws unblended in that tree's
    // draws, and drawn alone takes the game's path (preburst_models_shape).
    for (uint32_t i = 0; i < count; ++i) {
        const uint64_t model = reinterpret_cast<uintptr_t>(models[i]);
        uint32_t own = 0;
        for (const sl_ninja_binding* base : bases)
            own += base != nullptr ? sl_ninja_binding_find_node(base, model, nullptr) : 0u;
        if (own == 0)
            ++s.counts.shape_unmatched_models;
        if (sl_ninja_bindings_model_count(s.table, model) > own)
            ++s.counts.shape_shared;
        if (std::find(shape.blended.begin(), shape.blended.end(), model) == shape.blended.end())
            shape.blended.push_back(model);
        s.shaped_models.insert(model);
        preburst_model_check_written(models[i]); // the vertices the game's blend wrote, which no draw reads
    }
}

extern "C" int preburst_models_shape(const sl_ninja_binding* binding, const sl_ninja_morph** morph, float weights[3]) {
    State* s = state_now.load(std::memory_order_acquire);
    if (s == nullptr || binding == nullptr || s->shape_count.load(std::memory_order_relaxed) == 0)
        return 0;
    // A blended model drawn alone has no morph: the game's path draws the bytes the blend wrote.
    if (binding->walk == SL_NINJA_COMPILE_MODEL)
        return s->shaped_models.count(static_cast<uintptr_t>(binding->root)) != 0 ? -1 : 0;
    const auto found = s->shapes.find(static_cast<uintptr_t>(binding->root));
    if (found == s->shapes.end())
        return 0;
    const Shape& shape = found->second;
    const int w = binding->walk == SL_NINJA_COMPILE_MOTION ? 1 : 0;
    if (shape.bases[w] != binding->model || shape.drawn[w] == nullptr) {
#if defined(__DREAMCAST__)
        return 0;
#else
        return -1;
#endif
    }
    *morph = shape.drawn[w];
    std::copy(shape.weights, shape.weights + 3, weights);
    return 1;
}

extern "C" uint32_t preburst_models_shape_motion(const sl_ninja_binding* binding, const void* shape, float frame,
                                                 const sl_ninja_morph** morph, float* weights) {
    if (binding == nullptr || shape == nullptr || morph == nullptr || weights == nullptr ||
        binding->walk != SL_NINJA_COMPILE_MOTION)
        return 0;
    const HostScope scope;
    State& s = state();
    const std::lock_guard<std::mutex> hold(s.lock);
    std::vector<ShapeMotion>& made = s.shape_motions[reinterpret_cast<uintptr_t>(shape)];
    const uintptr_t root = static_cast<uintptr_t>(binding->root);
    auto it = std::find_if(made.begin(), made.end(), [&](const ShapeMotion& m) { return m.root == root; });
    // A tree bound again since is another model: its morph is made again.
    if (it != made.end() && it->base != binding->model) {
        sl_ninja_shape_destroy(it->shape);
        made.erase(it);
        it = made.end();
    }
    if (it == made.end()) {
#if defined(__DREAMCAST__)
        if (const sl_ninja_binding* with_src = ensure_lazy_bound_locked(s, root, SL_NINJA_COMPILE_MOTION, false, true))
            binding = with_src;
#endif
        it = made.insert(made.end(), ShapeMotion{root, binding->model, make_shape_motion(s, *binding, shape)});
    }
    if (it->shape == nullptr)
        return 0;
    *morph = sl_ninja_shape_morph(it->shape);
    return sl_ninja_shape_weights(it->shape, frame, weights, SL_MESH_MAX_MORPH_TARGETS);
}

extern "C" void preburst_models_release_shapes(void) {
    State* s = state_now.load(std::memory_order_acquire);
    if (s == nullptr)
        return;
    const HostScope scope;
    const std::lock_guard<std::mutex> hold(s->lock);
    for (auto& [root, shape] : s->shapes)
        destroy_shape(shape);
    s->shapes.clear();
    s->shaped_models.clear();
    s->shape_count.store(0, std::memory_order_relaxed);
    for (auto& [motion, made] : s->shape_motions)
        for (const ShapeMotion& m : made)
            sl_ninja_shape_destroy(m.shape);
    s->shape_motions.clear();
}

extern "C" void preburst_models_frame(void) {
#if defined(__DREAMCAST__)
    State* s = state_now.load(std::memory_order_acquire);
    if (s != nullptr)
        ++s->frame_id;
#endif
}

extern "C" const sl_ninja_binding* preburst_models_find(const void* root, uint32_t walk) {
    State* s = state_now.load(std::memory_order_acquire);
    if (s == nullptr || root == nullptr)
        return nullptr;
    // A walk the game begins at a node of a bound tree, as its draw of one part of a model does (njDrawObject of a
    // node's child), draws that tree's nodes it reaches.
    const uint64_t at = reinterpret_cast<uintptr_t>(root);
    const sl_ninja_binding* binding = sl_ninja_bindings_find(s->table, at, walk);
    if (binding == nullptr && walk != SL_NINJA_COMPILE_MODEL)
        binding = sl_ninja_bindings_find_inner(s->table, at, walk);
#if defined(__DREAMCAST__)
    if (binding != nullptr) {
        if (Unit* u = dc_unpack_unit(binding->user); u != nullptr) {
            const uint32_t f = s->frame_id;
            u->last_use = f;
            const uint32_t midx = dc_unpack_midx(binding->user);
            if (midx < u->model_last_tick.size())
                u->model_last_tick[midx] = static_cast<uint8_t>(f) ? static_cast<uint8_t>(f) : 1u;
        }
        return binding;
    }
    const HostScope scope;
    const std::lock_guard<std::mutex> hold(s->lock);
    return ensure_lazy_bound_locked(*s, static_cast<uintptr_t>(at), walk, true);
#else
    return binding;
#endif
}

extern "C" uint64_t preburst_models_owner(const sl_ninja_binding* binding) {
    if (binding == nullptr)
        return 0;
    // The unit's hash, the root's offset in the console's memory, which the game's heap gives the same from run to
    // run, and the walk: an integer, so the ids made of it are the same in every run. A root in a loaded image's
    // data gives its offset in the image, the same too, and a root elsewhere in the host's memory its address, the
    // same from frame to frame.
#if defined(__DREAMCAST__)
    const Unit* unit = dc_unpack_unit(binding->user);
    return (unit != nullptr ? unit->hash : 0ull) ^ (binding->root * 0x9E3779B97F4A7C15ull) ^
           (uint64_t{binding->walk} << 56);
#else
    const Unit* unit = static_cast<const Unit*>(binding->user);
    uint64_t key[3] = {unit != nullptr ? unit->hash : 0, binding->root, binding->walk};
    const void* root = reinterpret_cast<const void*>(static_cast<uintptr_t>(binding->root));
    if (preburst_heap_owns(root))
        key[1] -= reinterpret_cast<uintptr_t>(sl_dolphin_os_memory_base());
    else if (unit != nullptr && unit->image != 0)
        key[1] -= unit->image; // a tree of the game's code: its offset in its image, the same in every run
    return sl_hash_xxh3(key, sizeof key, 0);
#endif
}

extern "C" int preburst_models_bind_compiled(const void* root, uint32_t walk, const sl_ninja_model* model,
                                             const sl_ninja_binding_node* nodes, uint32_t count, uint64_t hash) {
    const HostScope scope;
    State& s = state();
    const std::lock_guard<std::mutex> hold(s.lock);
    if (s.table == nullptr || model == nullptr)
        return 0;
    auto& kept = s.units[hash];
    if (kept == nullptr) {
        kept = std::make_unique<Unit>();
        kept->hash = hash;
    }
    sl_ninja_binding_desc desc{};
    desc.walk = walk;
    desc.root = reinterpret_cast<uintptr_t>(root);
    desc.model = model;
    desc.nodes = count != 0 ? nodes : nullptr;
    desc.node_count = count;
#if defined(__DREAMCAST__)
    desc.user = dc_pack_user(kept.get(), 0u);
#else
    desc.user = kept.get();
#endif
    if (sl_ninja_bindings_bind(s.table, &desc, nullptr) != SL_OK)
        return 0;
    for (uint32_t i = 0; i < count; ++i)
        s.compiled.insert(static_cast<uintptr_t>(nodes[i].model));
    s.plists.clear();
    take_from_idle(s, *kept);
    ++kept->refs;
    return 1;
}

extern "C" const sl_ninja_binding* preburst_models_compile_host(const void* root, uint32_t walk) {
    if (root == nullptr || preburst_heap_owns(root))
        return nullptr;
    const HostScope scope;
    State& s = state();
    const std::lock_guard<std::mutex> hold(s.lock);
    if (s.table == nullptr || s.host_tried.count({reinterpret_cast<uintptr_t>(root), walk}) != 0)
        return nullptr;
    const bool logged = s.host_tried.size() < host_tried_kept;
    if (logged)
        s.host_tried.emplace(reinterpret_cast<uintptr_t>(root), walk);
    ++s.counts.host_tries;
    // Only a loaded image's data holds a tree whose bytes stay the same for the run, as a binding by its root needs:
    // a tree on the host's stack or heap is left unbound, counted as such where it draws.
    const uintptr_t image = image_of(root);
    if (image == 0)
        return nullptr;
    const uint64_t offset = reinterpret_cast<uintptr_t>(root) - image;
    const uint32_t flags = walk | SL_NINJA_COMPILE_ALL_NODES;
    sl_ninja_model* model = nullptr;
    std::vector<sl_ninja_host_node> nodes(16);
    sl_result r = sl_ninja_compile_chunk_host(root, flags, &model, nodes.data(), static_cast<uint32_t>(nodes.size()));
    if (r == SL_OK && sl_ninja_model_nodes(model, nullptr) > nodes.size()) {
        nodes.resize(sl_ninja_model_nodes(model, nullptr));
        sl_ninja_model_release(model);
        r = sl_ninja_compile_chunk_host(root, flags, &model, nodes.data(), static_cast<uint32_t>(nodes.size()));
    }
    const char* refused = r != SL_OK ? sl_result_string(r) : nullptr;
    const uint32_t count = r == SL_OK ? sl_ninja_model_nodes(model, nullptr) : 0;
    nodes.resize(count);
    std::vector<sl_ninja_binding_node> bound;
    std::vector<uint64_t> inner;
    for (uint32_t i = 0; i < count && refused == nullptr; ++i) {
        const sl_ninja_host_node& n = nodes[i];
        const auto* m = static_cast<const sl_ninja_host_chunk_model*>(n.model);
        // Every part the draws take must stay as the compile read it: in an image's data, as the root is.
        if ((n.object != nullptr && image_of(n.object) == 0) ||
            (m != nullptr && (image_of(m) == 0 || (m->vertices != nullptr && image_of(m->vertices) == 0) ||
                              (m->polygons != nullptr && image_of(m->polygons) == 0))))
            refused = "a node, model or list of it lies outside the images' data";
        else if (m != nullptr)
            bound.push_back(sl_ninja_binding_node{reinterpret_cast<uintptr_t>(m), i, 0});
        if (n.object != nullptr && n.object != root && walk != SL_NINJA_COMPILE_MODEL)
            inner.push_back(reinterpret_cast<uintptr_t>(n.object));
    }
    const uint64_t key[3] = {sl_ninja_model_key(model), offset, walk};
    const uint64_t hash = sl_hash_xxh3(key, sizeof key, 0);
    if (refused == nullptr && s.units.count(hash) != 0)
        refused = "a unit of its hash is held already";
    const sl_ninja_binding* binding = nullptr;
    if (refused == nullptr) {
        sl_ninja_binding_desc desc{};
        desc.walk = walk;
        desc.root = reinterpret_cast<uintptr_t>(root);
        desc.model = model;
        desc.nodes = bound.empty() ? nullptr : bound.data();
        desc.node_count = static_cast<uint32_t>(bound.size());
        desc.inner = inner.empty() ? nullptr : inner.data();
        desc.inner_count = static_cast<uint32_t>(inner.size());
        auto unit = std::make_unique<Unit>();
#if defined(__DREAMCAST__)
        desc.user = dc_pack_user(unit.get(), 0u);
#else
        desc.user = unit.get();
#endif
        if ((r = sl_ninja_bindings_bind(s.table, &desc, &binding)) != SL_OK)
            refused = sl_result_string(r);
        else {
            unit->hash = hash;
            unit->image = image;
            unit->models.push_back(model);
            unit->refs = 1;
            sl_ninja_model_counts c{};
            c.struct_size = sizeof c;
            if (sl_ninja_model_get_counts(model, &c) == SL_OK) {
                unit->sections = c.sections;
                unit->vertices = c.vertices;
            }
            ++s.counts.class_bindings[unit->cls];
            s.units.emplace(hash, std::move(unit));
            for (const sl_ninja_binding_node& n : bound)
                s.compiled.insert(static_cast<uintptr_t>(n.model));
            s.plists.clear();
        }
    }
    if (refused != nullptr) {
        sl_ninja_model_release(model);
        ++s.counts.host_failures;
        if (logged)
            SL_WARN("preburst.models",
                    "the chunk %s at +0x%" PRIx64 " of a loaded image cannot be compiled from the "
                    "host's memory under the %s walk: %s; it draws nothing",
                    walk == SL_NINJA_COMPILE_MODEL ? "model" : "tree", offset, walk_name(walk), refused);
        return nullptr;
    }
    ++s.counts.host_compiles;
    if (logged)
        SL_INFO("preburst.models",
                "the chunk %s at +0x%" PRIx64 " of a loaded image, which no load binds, compiled "
                "from the host's memory at its first draw under the %s walk: %u nodes, %016" PRIx64,
                walk == SL_NINJA_COMPILE_MODEL ? "model" : "tree", offset, walk_name(walk), count, hash);
    return binding;
}

extern "C" void preburst_models_get_counts(preburst_models_counts* out) {
    if (out == nullptr)
        return;
    const HostScope scope;
    State& s = state();
    const std::lock_guard<std::mutex> hold(s.lock);
    *out = s.counts;
    out->written = s.written.size();
    out->shapes = s.shapes.size();
    out->shape_held = 0;
    for (const auto& [root, shape] : s.shapes)
        for (const std::vector<ShapeMorph>& morphs : shape.morphs)
            for (const ShapeMorph& m : morphs)
                out->shape_held += m.morph != nullptr ? 1u : 0u;
    out->shape_motion_held = 0;
    for (const auto& [motion, made] : s.shape_motions)
        for (const ShapeMotion& m : made)
            out->shape_motion_held += m.shape != nullptr ? 1u : 0u;
    out->bindings = out->units = out->models = out->entry_bytes = out->model_bytes = out->sections = out->vertices = 0;
    out->idle = s.idle.size();
    sl_ninja_bindings_counts table{};
    if (s.table != nullptr && sl_ninja_bindings_get_counts(s.table, &table) == SL_OK)
        out->bindings = table.bindings;
    for (const auto& [hash, unit] : s.units) {
        ++out->units;
        out->models += unit->models.size();
        out->entry_bytes += unit->entry_bytes;
        out->model_bytes += unit->model_bytes;
        out->sections += unit->sections;
        out->vertices += unit->vertices;
    }
}

extern "C" void preburst_models_print(void) {
    preburst_models_counts c{};
    preburst_models_get_counts(&c);
    uint64_t files = 0, found = 0, misses = 0;
    for (const preburst_models_relocator_counts& r : c.relocators) {
        files += r.files;
        found += r.found;
        misses += r.misses;
    }
    std::printf("preburst_models: files %" PRIu64 " found %" PRIu64 " misses %" PRIu64 " reads %" PRIu64
                " reused %" PRIu64 " released %" PRIu64 " failures %" PRIu64 " unbinds %" PRIu64 "\n",
                files, found, misses, c.reads, c.reused, c.released, c.failures, c.unbinds);
    std::printf("preburst_models: held bindings %" PRIu64 " units %" PRIu64 " idle %" PRIu64 " models %" PRIu64
                " entry_bytes %" PRIu64 " model_bytes %" PRIu64 " sections %" PRIu64 " vertices %" PRIu64 "\n",
                c.bindings, c.units, c.idle, c.models, c.entry_bytes, c.model_bytes, c.sections, c.vertices);
    std::printf("preburst_models: load_us %" PRIu64 " hash_us %" PRIu64 " unbound %" PRIu64 " written %" PRIu64
                " unresolved_writes %" PRIu64 " buffer_models %" PRIu64 " buffer_offsets %" PRIu64
                " list_stores %" PRIu64 " unresolved_list_bytes %" PRIu64 " pair_lists %" PRIu64
                " pair_unfollowed %" PRIu64 " pair_scrolls %" PRIu64 "\n",
                c.load_ns / 1000, c.hash_ns / 1000, c.unbound_draws, c.written, c.unresolved_writes, c.buffer_models,
                c.buffer_offsets, c.list_stores, c.unresolved_list_bytes, c.pair_lists, c.pair_unfollowed,
                c.pair_scrolls);
    std::printf("preburst_models: held by class");
    for (uint32_t cls = 0; cls < PREBURST_DRAW_CLASSES; ++cls)
        std::printf(" %s %" PRIu64, preburst_import::class_name(static_cast<sl_draw_class>(cls)),
                    c.class_bindings[cls]);
    std::printf("\n");
    std::printf("preburst_models: shape_blends %" PRIu64 " shape_unbound %" PRIu64 " shapes %" PRIu64
                " shape_morphs %" PRIu64 " shape_reused %" PRIu64 " shape_failures %" PRIu64 " shape_held %" PRIu64
                " shape_unmatched_nodes %" PRIu64 " shape_spread_vertices %" PRIu64 " shape_weight_changes %" PRIu64
                " shape_unmatched_models %" PRIu64 " shape_shared %" PRIu64 "\n",
                c.shape_blends, c.shape_unbound, c.shapes, c.shape_morphs, c.shape_reused, c.shape_failures,
                c.shape_held, c.shape_unmatched_nodes, c.shape_spread_vertices, c.shape_weight_changes,
                c.shape_unmatched_models, c.shape_shared);
    std::printf("preburst_models: shape_motions %" PRIu64 " shape_motion_morphs %" PRIu64
                " shape_motion_failures %" PRIu64 " shape_motion_held %" PRIu64 "\n",
                c.shape_motions, c.shape_motion_morphs, c.shape_motion_failures, c.shape_motion_held);
    std::printf("preburst_models: host_tries %" PRIu64 " host_compiles %" PRIu64 " host_failures %" PRIu64 "\n",
                c.host_tries, c.host_compiles, c.host_failures);
    for (int r = 0; r < PREBURST_RELOCATORS; ++r) {
        const preburst_models_relocator_counts& k = c.relocators[r];
        std::printf("preburst_models: %s files %" PRIu64 " found %" PRIu64 " empty %" PRIu64 " trees %" PRIu64
                    " models %" PRIu64 " misses %" PRIu64 "\n",
                    relocator_names[r], k.files, k.found, k.empty, k.trees, k.models, k.misses);
    }
    const HostScope scope;
    State& s = state();
    const std::lock_guard<std::mutex> hold(s.lock);
    std::vector<std::pair<uint64_t, const Miss*>> listed;
    for (const auto& [hash, miss] : s.misses)
        listed.emplace_back(hash, &miss);
    std::sort(listed.begin(), listed.end(), [](const auto& a, const auto& b) {
        const int by_name = std::strcmp(a.second->name, b.second->name);
        return by_name != 0 ? by_name < 0 : a.first < b.first;
    });
    for (const auto& [hash, miss] : listed)
        std::printf("preburst_models_miss: %s %s %016" PRIx64 " %" PRIu32 " x%" PRIu64 "\n",
                    relocator_names[miss->relocator], miss->name[0] != '\0' ? miss->name : "-", hash, miss->size,
                    miss->count);
    std::vector<std::pair<uintptr_t, const Unbound*>> drawn;
    for (const auto& [at, u] : s.unbound)
        drawn.emplace_back(at, &u);
    std::sort(drawn.begin(), drawn.end(),
              [](const auto& a, const auto& b) { return a.second->count > b.second->count; });
    for (const auto& [at, u] : drawn) {
        if (u->relocator >= 0)
            std::printf("preburst_models_unbound: %s x%" PRIu64 " in %s %s %016" PRIx64 " +0x%" PRIx64 "\n",
                        u->ginja ? "ginja" : "chunk", u->count, relocator_names[u->relocator],
                        u->name[0] != '\0' ? u->name : "-", u->hash, u->offset);
        else if (u->console)
            std::printf("preburst_models_unbound: %s x%" PRIu64 " in no relocated block, at 0x%08" PRIx64 "\n",
                        u->ginja ? "ginja" : "chunk", u->count, uint64_t{0x80000000u} + u->offset);
        else
            std::printf("preburst_models_unbound: %s x%" PRIu64 " in no relocated block, in the host's memory\n",
                        u->ginja ? "ginja" : "chunk", u->count);
    }
    std::fflush(stdout);
}

extern "C" sl_draw_class preburst_models_draw_class(const sl_ninja_binding* binding) {
    if (class_over != SL_DRAW_CLASS_UNKNOWN)
        return class_over;
#if defined(__DREAMCAST__)
    const Unit* u = binding != nullptr ? dc_unpack_unit(binding->user) : nullptr;
    return u != nullptr ? u->cls : SL_DRAW_CLASS_UNKNOWN;
#else
    return binding != nullptr && binding->user != nullptr ? static_cast<const Unit*>(binding->user)->cls
                                                          : SL_DRAW_CLASS_UNKNOWN;
#endif
}

extern "C" sl_draw_class preburst_draw_class_over(sl_draw_class cls) {
    const sl_draw_class was = class_over;
    class_over = cls;
    return was;
}
