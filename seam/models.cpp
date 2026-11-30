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
// The chunk draws' seam (seam/chunk.cpp) finds each tree's binding by its root (preburst_models_find), and the game's
// writes to a model's bytes mark it written (preburst_models_written): its draws take the game's own path, and a load
// or free over it forgets the mark. The proportions' blend is drawn instead (step 17g, preburst_models_shaped): each
// walk's binding of the blended tree gets a morph whose keys are the samples' compiled models, made while the samples
// are bound and kept by their keys, and its draws draw the morph at the blend's weights (preburst_models_shape).
#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include "model_store.hpp"

#include <sonar/alloc.h>
#include <sonar/dev/alloc.h>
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
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

using namespace preburst_import;

// The entries' bytes kept read while nothing binds their models.
constexpr uint64_t idle_budget = 16u << 20;
// The distinct missed files and unbound models the report lists; the counts go on past them.
constexpr size_t misses_kept = 4096, unbound_kept = 4096;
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
// and the offsets of the nodes' models with their indices in it.
struct Compile {
    uint32_t root;
    uint32_t walk;
    bool tree;
    uint32_t model;
    std::vector<std::pair<uint32_t, uint32_t>> nodes;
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
    std::vector<Compile> compiles;
    std::vector<sl_ninja_model*> models;
    uint64_t refs = 0; // bindings held
    bool idle = false;
    std::list<Unit*>::iterator idle_at;
};

// A block a relocator relocated: its bytes' hash and the unit read for it, NULL for a miss.
struct Block {
    uint32_t size;
    int32_t relocator;
    uint64_t hash;
    Unit* unit;
    char name[name_most];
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
constexpr size_t shape_morphs_kept = 8;

// A tree the game blends: the weights of its last blend, and for the static walk [0] and the motion walk [1] the model
// bound, the morphs made, and the one its draws draw by, NULL when none could be made.
struct Shape {
    float weights[3] = {};
    const sl_ninja_model* bases[2] = {};
    sl_ninja_morph* drawn[2] = {};
    std::vector<ShapeMorph> morphs[2];
    std::vector<uintptr_t> blended; // the models its blends wrote, each once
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
    std::set<uintptr_t> written; // the models preburst_models_written marked
    std::atomic<uint64_t> written_count{0};
    std::map<uintptr_t, Shape> shapes; // the blended trees, by their roots
    std::atomic<uint64_t> shape_count{0};
    uint64_t shape_uses = 0;
    std::unordered_set<uintptr_t> shaped_models; // the blended trees' blended models
    preburst_models_counts counts{};
};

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

uint64_t elapsed_ns(std::chrono::steady_clock::time_point since) {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - since).count());
}

void release(State& s, Unit& unit) {
    for (sl_ninja_model* model : unit.models)
        sl_ninja_model_release(model);
    ++s.counts.released;
}

// Called by the table for each binding an unbind removes: a unit nothing binds goes idle.
void unbound_one(const sl_ninja_binding* binding, void* context) {
    State& s = *static_cast<State*>(context);
    Unit& unit = *static_cast<Unit*>(binding->user);
    ++s.counts.unbinds;
    --s.counts.class_bindings[unit.cls];
    if (unit.refs > 0 && --unit.refs == 0 && !unit.idle) {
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

// Forgets every block that overlaps [start, start + size), unbinding what each bound, and the morphs of the blended
// trees whose roots lie in it. Blocks never overlap one another, as each load forgets those its bytes overlap before it
// is kept.
void forget(State& s, uintptr_t start, uint64_t size) {
    auto it = s.blocks.lower_bound(start);
    if (it != s.blocks.begin()) {
        auto before = std::prev(it);
        if (before->first + before->second.size > start)
            it = before;
    }
    while (it != s.blocks.end() && it->first < start + size) {
        if (it->second.unit != nullptr && s.table != nullptr)
            sl_ninja_bindings_unbind(s.table, it->first, it->second.size, unbound_one, &s);
        it = s.blocks.erase(it);
    }
    for (auto w = s.written.lower_bound(start); w != s.written.end() && *w < start + size;)
        w = s.written.erase(w);
    s.written_count.store(s.written.size(), std::memory_order_relaxed);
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
}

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
    } else {
        ++s.counts.shape_morphs;
        sl_ninja_morph_counts moved{};
        moved.struct_size = sizeof moved;
        if (sl_ninja_morph_get_counts(made.morph, &moved) == SL_OK) {
            s.counts.shape_unmatched_nodes += moved.unmatched_nodes;
            s.counts.shape_spread_vertices += moved.spread_vertices;
            s.counts.shape_weight_changes += moved.weight_changes;
        }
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
    Bytes bytes;
    sl_result r = sl_fs_size(file, &length);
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
                        c.model,
                        {}};
        for (uint32_t n = 0; n < c.node_count; ++n) {
            const StoredNode& node = store.nodes[c.first_node + n];
            if (node.model != no_offset)
                compile.nodes.emplace_back(node.model, n);
        }
        unit->compiles.push_back(std::move(compile));
    }
    ++s.counts.reads;
    Unit* kept = unit.get();
    s.units.emplace(hash, std::move(unit));
    return kept;
}

// Binds each of the unit's compiles at the block at data.
void bind(State& s, Unit& unit, uintptr_t data, preburst_models_relocator_counts& counts) {
    std::vector<sl_ninja_binding_node> nodes;
    for (const Compile& c : unit.compiles) {
        nodes.clear();
        for (const auto& [model, index] : c.nodes)
            nodes.push_back(sl_ninja_binding_node{uint64_t{data} + model, index, 0});
        sl_ninja_binding_desc desc{};
        desc.walk = c.walk;
        desc.root = uint64_t{data} + c.root;
        desc.model = unit.models[c.model];
        desc.nodes = nodes.empty() ? nullptr : nodes.data();
        desc.node_count = static_cast<uint32_t>(nodes.size());
        desc.user = &unit;
        const sl_result r = sl_ninja_bindings_bind(s.table, &desc, nullptr);
        if (r != SL_OK) {
            ++s.counts.failures;
            SL_ERROR("preburst.models", "the root at offset 0x%x of %016" PRIx64 " cannot be bound: %s", c.root,
                     unit.hash, sl_result_string(r));
            continue;
        }
        ++unit.refs;
        ++s.counts.class_bindings[unit.cls];
        ++(c.tree ? counts.trees : counts.models);
    }
}

} // namespace

extern "C" void preburst_models_load(int32_t relocator, const void* data, uint32_t size, const char* name) {
    if (data == nullptr || size == 0 || relocator < 0 || relocator >= PREBURST_RELOCATORS)
        return;
    // A size past the console's memory, which a game's slip could give, is cut where the memory ends.
    if (preburst_heap_owns(data)) {
        const uintptr_t base = reinterpret_cast<uintptr_t>(sl_dolphin_os_memory_base());
        const uint64_t left = base + sl_dolphin_os_memory_size() - reinterpret_cast<uintptr_t>(data);
        if (size > left)
            size = static_cast<uint32_t>(left);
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

    Block block{size, relocator, hash, unit, {}};
    copy_name(block.name, name);
    s.blocks.emplace(at, block);
    if (unit != nullptr) {
        ++counts.found;
        if (unit->compiles.empty())
            ++counts.empty;
        bind(s, *unit, at, counts);
        if (unit->refs == 0 && !unit->idle) {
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

extern "C" void preburst_models_written(const void* model) {
    if (model == nullptr)
        return;
    const HostScope scope;
    State& s = state();
    const std::lock_guard<std::mutex> hold(s.lock);
    s.written.insert(reinterpret_cast<uintptr_t>(model));
    s.written_count.store(s.written.size(), std::memory_order_relaxed);
}

extern "C" int preburst_models_is_written(const void* model) {
    State* s = state_now.load(std::memory_order_acquire);
    if (s == nullptr || s->written_count.load(std::memory_order_relaxed) == 0)
        return 0;
    const std::lock_guard<std::mutex> hold(s->lock);
    return s->written.count(reinterpret_cast<uintptr_t>(model)) != 0;
}

extern "C" int preburst_models_tree_written(const sl_ninja_binding* binding) {
    State* s = state_now.load(std::memory_order_acquire);
    if (s == nullptr || binding == nullptr || s->written_count.load(std::memory_order_relaxed) == 0)
        return 0;
    const std::lock_guard<std::mutex> hold(s->lock);
    for (uint32_t i = 0; i < binding->node_count; ++i)
        if (s->written.count(static_cast<uintptr_t>(binding->nodes[i].model)) != 0)
            return 1;
    return 0;
}

extern "C" void preburst_models_plist_written(const void* plist) {
    if (plist == nullptr)
        return;
    const HostScope scope;
    State& s = state();
    uintptr_t marked = 0;
    {
        const std::lock_guard<std::mutex> hold(s.lock);
        const uintptr_t at = reinterpret_cast<uintptr_t>(plist);
        auto it = s.blocks.upper_bound(at);
        if (it != s.blocks.begin() && (--it)->first + it->second.size > at && it->second.unit != nullptr) {
            // A bound node's model is an NJS_CNK_MODEL laid out in the block: its polygon list's pointer follows its
            // vertex list's.
            for (const Compile& c : it->second.unit->compiles) {
                for (const auto& [offset, index] : c.nodes) {
                    if (offset + 2 * sizeof(void*) > it->second.size)
                        continue;
                    const void* list = nullptr;
                    std::memcpy(&list, reinterpret_cast<const unsigned char*>(it->first) + offset + sizeof(void*),
                                sizeof list);
                    if (list == plist) {
                        marked = it->first + offset;
                        break;
                    }
                }
                if (marked != 0)
                    break;
            }
        }
        if (marked == 0) {
            ++s.counts.unresolved_writes;
            return;
        }
    }
    preburst_models_written(reinterpret_cast<const void*>(marked));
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
    if (shape.bases[w] != binding->model || shape.drawn[w] == nullptr)
        return -1;
    *morph = shape.drawn[w];
    std::copy(shape.weights, shape.weights + 3, weights);
    return 1;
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
}

extern "C" const sl_ninja_binding* preburst_models_find(const void* root, uint32_t walk) {
    State* s = state_now.load(std::memory_order_acquire);
    if (s == nullptr || root == nullptr)
        return nullptr;
    return sl_ninja_bindings_find(s->table, reinterpret_cast<uintptr_t>(root), walk);
}

extern "C" uint64_t preburst_models_owner(const sl_ninja_binding* binding) {
    if (binding == nullptr)
        return 0;
    // The unit's hash, the root's offset in the console's memory, which the game's heap gives the same from run to
    // run, and the walk: an integer, so the ids made of it are the same in every run. A root in the host's memory
    // gives its address, the same from frame to frame.
    const Unit* unit = static_cast<const Unit*>(binding->user);
    uint64_t key[3] = {unit != nullptr ? unit->hash : 0, binding->root, binding->walk};
    const void* root = reinterpret_cast<const void*>(static_cast<uintptr_t>(binding->root));
    if (preburst_heap_owns(root))
        key[1] -= reinterpret_cast<uintptr_t>(sl_dolphin_os_memory_base());
    return sl_hash_xxh3(key, sizeof key, 0);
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
    desc.user = kept.get();
    if (sl_ninja_bindings_bind(s.table, &desc, nullptr) != SL_OK)
        return 0;
    take_from_idle(s, *kept);
    ++kept->refs;
    return 1;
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
                " unresolved_writes %" PRIu64 "\n",
                c.load_ns / 1000, c.hash_ns / 1000, c.unbound_draws, c.written, c.unresolved_writes);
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
    return binding != nullptr && binding->user != nullptr ? static_cast<const Unit*>(binding->user)->cls
                                                          : SL_DRAW_CLASS_UNKNOWN;
}

extern "C" sl_draw_class preburst_draw_class_over(sl_draw_class cls) {
    const sl_draw_class was = class_over;
    class_over = cls;
    return was;
}
