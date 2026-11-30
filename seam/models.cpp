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
// writes to a model's bytes mark it written (preburst_models_written): its draws take the game's own path until step
// 17g draws them, and a load or free over it forgets the mark.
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

// Forgets every block that overlaps [start, start + size), unbinding what each bound. Blocks never overlap one
// another, as each load forgets those its bytes overlap before it is kept.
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
