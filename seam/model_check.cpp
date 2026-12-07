// SPDX-License-Identifier: GPL-3.0-or-later
// The models' check (--check-models, step 17g): a test's proof that the game writes no bound model's bytes that no
// seam reports. A bound model is drawn from what it was compiled from, with the values the seams hand its draws
// (seam/models.cpp), so a write to its bytes that no seam reports changes nothing drawn, and the picture is no longer
// the console's. With the check on, each draw of a bound tree (seam/chunk.cpp) hashes the bytes of each model its
// nodes bind: a chunk model, its vertex list and its polygon list up to their ends; a Ginja model, its vertex arrays
// and their data, its records, their parameters and their display lists. The hash is compared with the one kept for
// the model since its last draw. A change a seam reported in between (preburst_model_check_written: a texture slot, a
// blend) is kept as the new hash; any other counts as unreported, and the first models it happens to are logged with
// the loaded file they lie in. A load or free over a model forgets its hash. The model's first draw keeps its first
// hash, so a write before it is not seen. It reads the game's types, so it links only with the game.
#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include "ginja/GinjaMaterialState.h"
#include "ginja/GinjaModel.h"

#include <sonar/alloc.h>
#include <sonar/hash.h>
#include <sonar/kit/ninja/ninja.h>
#include <sonar/log.h>

#include <atomic>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <vector>

namespace {

// A list or an array past this is taken for one the walk cannot end, and hashed no further.
constexpr size_t most_bytes = 16u << 20;
// The Ginja vertex arrays a model can name; a list without its end by then is cut there.
constexpr size_t most_arrays = 64;
// The models with unreported changes whose places are logged; the count goes on past them.
constexpr size_t logged_most = 32;

struct HostScope {
    HostScope() { sl_mem_host_scope_begin(); }
    ~HostScope() { sl_mem_host_scope_end(); }
    HostScope(const HostScope&) = delete;
    HostScope& operator=(const HostScope&) = delete;
};

struct Kept {
    uint64_t hash;
    bool reported; // a seam reported a write to it since its hash was taken
};

struct Logged {
    uintptr_t model;
    int ginja;
    uint64_t count;
    uint64_t first_draw; // the check's draw that first found it changed
    char place[64];
};

std::atomic<bool> checking{false};
std::mutex lock;
std::map<uintptr_t, Kept> kept; // by the model's address
std::vector<Logged> logged;
preburst_model_check_counts counts{};

uint16_t r16(const uint8_t* p) {
    uint16_t v;
    std::memcpy(&v, p, 2);
    return v;
}

uint32_t r32(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    return v;
}

// The bytes of a chunk vertex list in the host's order, as sl_ninja_chunk_list_to_host leaves it, up to and with its
// end; 0 when it has none within most_bytes.
size_t vertex_list_bytes(const uint8_t* list) {
    size_t at = 0;
    while (at + 4 <= most_bytes) {
        const uint32_t header = r32(list + at);
        if ((header & 0xFFu) == 0xFFu)
            return at + 4;
        at += 4 * (1 + static_cast<size_t>(header >> 16));
    }
    return 0;
}

// A polygon chunk's bytes from its header at p, in the host's order, as the kit steps them (sl_ninja_chunk_list_size);
// 0 for a type Ninja does not define.
size_t polygon_chunk_bytes(const uint8_t* p) {
    const uint16_t header = r16(p);
    const uint32_t type = header & 0xFFu;
    if (header == 0x00FFu)
        return 2;
    if (type < 8)
        return type <= 5 ? 2 : 0;
    if (type < 16)
        return type <= 9 ? 4 : 0;
    if (type < 64) {
        if (!(type <= 31 || (type >= 56 && type <= 58)))
            return 0;
        const int16_t n = static_cast<int16_t>(r16(p + 2));
        return n < 0 ? 0 : 4 + 2 * static_cast<size_t>(n);
    }
    return type <= 75 ? 4 + 2 * static_cast<size_t>(r16(p + 2)) : 0;
}

// The bytes of a chunk polygon list in the host's order, up to and with its end; 0 when it has none or a chunk the
// walk does not know comes first.
size_t polygon_list_bytes(const uint8_t* list) {
    size_t at = 0;
    while (at + 2 <= most_bytes) {
        const bool end = r16(list + at) == 0x00FFu;
        const size_t bytes = polygon_chunk_bytes(list + at);
        if (bytes == 0)
            return 0;
        at += bytes;
        if (end)
            return at;
    }
    return 0;
}

// Adds the size bytes at p, when there are any, to the hash.
void add(sl_hash_state& h, const void* p, size_t size, uint64_t& bytes) {
    if (p == nullptr || size == 0)
        return;
    sl_hash_update(&h, p, size);
    bytes += size;
}

// The hash of the chunk model at model: its own fields, then its lists. *whole is false when a list could not be
// walked to its end, which is hashed no further.
uint64_t chunk_hash(const sl_ninja_host_chunk_model* model, uint64_t& bytes, bool& whole) {
    sl_hash_state h;
    sl_hash_reset(&h, 0);
    add(h, model, sizeof *model, bytes);
    for (int list = 0; list < 2; ++list) {
        const uint8_t* p = static_cast<const uint8_t*>(list == 0 ? model->vertices : model->polygons);
        if (p == nullptr)
            continue;
        const size_t size = list == 0 ? vertex_list_bytes(p) : polygon_list_bytes(p);
        whole = whole && size != 0;
        add(h, p, size, bytes);
    }
    return sl_hash_digest(&h);
}

void add_records(sl_hash_state& h, const GinjaDrawRecord* records, uint32_t count, uint64_t& bytes) {
    if (records == nullptr)
        return;
    add(h, records, sizeof *records * count, bytes);
    for (uint32_t i = 0; i < count; ++i) {
        const GinjaDrawRecord& r = records[i];
        add(h, r.parameters, sizeof *r.parameters * r.parameter_count, bytes);
        add(h, r.display_list, r.display_list_size, bytes);
    }
}

// The hash of the Ginja model at model: its own fields, its vertex arrays and their data, and its two lists' records
// with their parameters and display lists. *whole is false when its arrays had no end within most_arrays.
uint64_t ginja_hash(const GinjaModel* model, uint64_t& bytes, bool& whole) {
    sl_hash_state h;
    sl_hash_reset(&h, 0);
    add(h, model, sizeof *model, bytes);
    if (const GinjaVertexArray* a = model->vertices; a != nullptr) {
        size_t n = 0;
        while (n < most_arrays && a[n].attribute != 0xFF)
            ++n;
        whole = whole && n < most_arrays;
        add(h, a, sizeof *a * (n + (n < most_arrays ? 1 : 0)), bytes);
        for (size_t i = 0; i < n; ++i) {
            const size_t size = a[i].size != 0 ? a[i].size : static_cast<size_t>(a[i].stride) * a[i].count;
            whole = whole && size <= most_bytes;
            add(h, a[i].data, size <= most_bytes ? size : 0, bytes);
        }
    }
    add_records(h, model->primary, model->primary_count, bytes);
    add_records(h, model->secondary, model->secondary_count, bytes);
    return sl_hash_digest(&h);
}

} // namespace

extern "C" {
int32_t preburst_model_check_active = 0;
}

extern "C" void preburst_model_check(int32_t on) {
    const std::lock_guard<std::mutex> hold(lock);
    if (on == 0) {
        const HostScope scope;
        kept.clear();
    }
    preburst_model_check_active = on != 0 ? 1 : 0;
    checking.store(on != 0, std::memory_order_release);
}

extern "C" void preburst_model_check_get_counts(preburst_model_check_counts* out) {
    const std::lock_guard<std::mutex> hold(lock);
    *out = counts;
}

extern "C" void preburst_model_check_print(void) {
    const std::lock_guard<std::mutex> hold(lock);
    std::printf("preburst_model_check: draws %" PRIu64 " models %" PRIu64 " bytes %" PRIu64 " reported %" PRIu64
                " unreported %" PRIu64 " unwalked %" PRIu64 "\n",
                counts.draws, counts.models, counts.bytes, counts.reported, counts.unreported, counts.unwalked);
    for (const Logged& l : logged)
        std::printf("preburst_model_check_unreported: %s x%" PRIu64 " from draw %" PRIu64 " in %s\n",
                    l.ginja ? "ginja" : "chunk", l.count, l.first_draw, l.place);
    std::fflush(stdout);
}

extern "C" void preburst_model_check_draw(const sl_ninja_binding* binding, int32_t ginja) {
    if (binding == nullptr || !checking.load(std::memory_order_acquire))
        return;
    const HostScope scope;
    std::vector<uintptr_t> found; // the models changed with no report, placed and logged outside the lock
    uint64_t draw = 0;
    {
        const std::lock_guard<std::mutex> hold(lock);
        draw = ++counts.draws;
        uintptr_t last = 0;
        for (uint32_t i = 0; i < binding->node_count; ++i) {
            // The nodes come in the order of their models' addresses: a model several nodes draw is hashed once.
            const uintptr_t at = static_cast<uintptr_t>(binding->nodes[i].model);
            if (at == last)
                continue;
            last = at;
            bool whole = true;
            const uint64_t hash =
                ginja != 0 ? ginja_hash(reinterpret_cast<const GinjaModel*>(at), counts.bytes, whole)
                           : chunk_hash(reinterpret_cast<const sl_ninja_host_chunk_model*>(at), counts.bytes, whole);
            ++counts.models;
            counts.unwalked += whole ? 0u : 1u;
            const auto [it, first] = kept.try_emplace(at, Kept{hash, false});
            Kept& k = it->second;
            if (!first && k.hash != hash) {
                if (k.reported) {
                    ++counts.reported;
                } else {
                    ++counts.unreported;
                    found.push_back(at);
                }
            }
            k.hash = hash;
            k.reported = false;
        }
    }
    for (const uintptr_t at : found) {
        char place[64];
        preburst_models_place(reinterpret_cast<const void*>(at), place, sizeof place);
        const std::lock_guard<std::mutex> hold(lock);
        auto l = logged.begin();
        while (l != logged.end() && l->model != at)
            ++l;
        if (l != logged.end()) {
            ++l->count;
            continue;
        }
        if (logged.size() >= logged_most)
            continue;
        Logged added{at, ginja != 0, 1, draw, {}};
        std::snprintf(added.place, sizeof added.place, "%s", place);
        logged.push_back(added);
        SL_WARN("preburst.models", "a write no seam reported: %s model in %s, at the check's draw %" PRIu64,
                ginja != 0 ? "Ginja" : "chunk", place, draw);
    }
}

extern "C" void preburst_model_check_written(const void* model) {
    if (model == nullptr || !checking.load(std::memory_order_acquire))
        return;
    const std::lock_guard<std::mutex> hold(lock);
    const auto it = kept.find(reinterpret_cast<uintptr_t>(model));
    if (it != kept.end())
        it->second.reported = true;
}

extern "C" void preburst_model_check_forget(const void* start, uint64_t size) {
    if (!checking.load(std::memory_order_acquire))
        return;
    const uintptr_t from = reinterpret_cast<uintptr_t>(start);
    const HostScope scope;
    const std::lock_guard<std::mutex> hold(lock);
    kept.erase(kept.lower_bound(from), kept.lower_bound(from + size));
}
