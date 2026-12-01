// SPDX-License-Identifier: GPL-3.0-or-later
// The game's objects as the owners of their draws' ids (preburst_seam.h, The game's objects). The game's walks mark
// each object's draw (override/TObject_render_nodes.cpp, TObject_render_deferred_nodes.cpp,
// TObject_render_shadows_for_each_node.cpp) and its end (override/TObject__TObject.cpp); the seams that give the kits
// ids (seam/chunk.cpp, seam/strip.cpp) take them here, so that a draw's id is its object's, its own key's (the model or
// the strip it draws) and a count of that pair's draws in the frame. A draw so pairs with the same object's draw of the
// last frame whatever else the frame drew before it, and an object that ends and another made at its address never
// pair.
//
// An object is its address as an offset in the console's memory, which the game's heap gives the same from run to run,
// with the count of the objects that ended there; one outside it, in the program's own data, its offset from this
// file's code, which the program keeps wherever it is loaded. The game's thread.
#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/alloc.h>
#include <sonar/hash.h>
#include <sonar/kit/dolphin_os/dolphin_os.h>
#include <sonar/render.h>

#include <unordered_map>
#include <vector>

namespace {

struct HostScope {
    HostScope() { sl_mem_host_scope_begin(); }
    ~HostScope() { sl_mem_host_scope_end(); }
    HostScope(const HostScope&) = delete;
    HostScope& operator=(const HostScope&) = delete;
};

struct Objects {
    std::vector<uint64_t> open;                         // the open objects' keys, the innermost last
    std::unordered_map<uint64_t, uint32_t> generations; // the objects that ended at each place
    std::unordered_map<uint64_t, uint32_t> counts;      // each owner's draws in the frame
};

// Never destroyed: the program's own objects end after its statics, at its exit.
Objects& objects() {
    static Objects* const state = [] {
        const HostScope scope;
        return new Objects();
    }();
    return *state;
}

// Where an object lies, the same in every run: its offset in the console's memory, or with the top bit set its
// offset from this file's code.
uint64_t place_of(const void* object) {
    const uintptr_t at = reinterpret_cast<uintptr_t>(object);
    if (preburst_heap_owns(object))
        return at - reinterpret_cast<uintptr_t>(sl_dolphin_os_memory_base());
    return (at - reinterpret_cast<uintptr_t>(&preburst_object_begin)) | 1ull << 63;
}

} // namespace

extern "C" void preburst_object_begin(const void* object) {
    Objects& o = objects();
    const uint64_t place = place_of(object);
    const auto it = o.generations.find(place);
    const uint64_t key[2] = {place, it != o.generations.end() ? it->second : 0u};
    const HostScope scope;
    o.open.push_back(sl_hash_xxh3(key, sizeof key, 0));
}

extern "C" void preburst_object_end(void) {
    Objects& o = objects();
    if (!o.open.empty())
        o.open.pop_back();
}

extern "C" void preburst_object_gone(const void* object) {
    Objects& o = objects();
    const HostScope scope;
    o.generations[place_of(object)]++;
}

extern "C" uint64_t preburst_object_draw_id(uint64_t key) {
    Objects& o = objects();
    uint64_t owner = key;
    if (!o.open.empty()) {
        const uint64_t pair[2] = {o.open.back(), key};
        owner = sl_hash_xxh3(pair, sizeof pair, 0);
    }
    const HostScope scope;
    return sl_id_make(owner, o.counts[owner]++);
}

extern "C" void preburst_object_frame_end(void) {
    const HostScope scope;
    objects().counts.clear();
}
