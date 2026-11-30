// SPDX-License-Identifier: GPL-3.0-or-later
// The 3D the game writes with GXBegin each frame, on sonarlib's Ninja kit (step 17i; preburst_seam.h, The game's 3D
// strips): its particle strips, trails, lines and fans. The overrides of the four functions that write them keep the
// game's arithmetic and write the vertices into the buffer here; each draw is one frame mesh in the scene's view
// (preburst_view_draw), drawn through the screen's seam in the draws' state (preburst_screen_draw_world), which is the
// only file that calls the kit.
//
// A draw's id is its family's, its caller's and its object's, hashed, with a count of that hash's draws in the frame:
// the caller's code address (the code the override returns to, or the code its caller returns to where the compiler
// inlines the override into it, the same in one build) as an offset from this file's code, which the program keeps
// wherever it is loaded, and the vertices' address as an offset in the console's memory, which the game's heap gives
// the same from run to run, or 0 for vertices elsewhere, on the host's stack or heap, whose draws the count tells
// apart. The same strip of the same object so has the same id from frame to frame and from run to run, and the
// presenter blends it with its last frame.
// The game's thread, one draw at a time.
#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/alloc.h>
#include <sonar/hash.h>
#include <sonar/kit/dolphin_os/dolphin_os.h>
#include <sonar/log.h>
#include <sonar/render.h>

#include <cstring>
#include <unordered_map>
#include <vector>

namespace {

struct HostScope {
    HostScope() { sl_mem_host_scope_begin(); }
    ~HostScope() { sl_mem_host_scope_end(); }
    HostScope(const HostScope&) = delete;
    HostScope& operator=(const HostScope&) = delete;
};

std::vector<preburst_screen_vertex> vertices; // the open draw's, and room for the largest yet
uint32_t open_count;                          // the open draw's vertices; 0 with none open
int32_t open_family;
int32_t open_primitive;
uint32_t open_width;
uint64_t open_owner;
std::unordered_map<uint64_t, uint32_t> ordinals; // each owner's draws in the frame
std::vector<uint64_t> frame_ids, last_ids;       // the draws' ids in this frame and the last, in their order
preburst_strip_counts counts;

// Whether GXBegin's primitive is one the screen's seam draws: GX_QUADS to GX_LINESTRIP, without GX_POINTS.
bool takes(int32_t primitive) {
    switch (primitive) {
    case 0x80: // GX_QUADS
    case 0x90: // GX_TRIANGLES
    case 0x98: // GX_TRIANGLESTRIP
    case 0xA0: // GX_TRIANGLEFAN
    case 0xA8: // GX_LINES
    case 0xB0: // GX_LINESTRIP
        return true;
    default: return false;
    }
}

// The draw's owner for its id (sl_id_make): the same in every run for the same family, caller and object.
uint64_t owner_of(int32_t family, const void* caller, const void* object) {
    uint64_t key[3] = {static_cast<uint64_t>(family),
                       reinterpret_cast<uintptr_t>(caller) - reinterpret_cast<uintptr_t>(&preburst_strip_begin), 0};
    if (preburst_heap_owns(object))
        key[2] = reinterpret_cast<uintptr_t>(object) - reinterpret_cast<uintptr_t>(sl_dolphin_os_memory_base());
    return sl_hash_xxh3(key, sizeof key, 0);
}

} // namespace

extern "C" int32_t preburst_strip_on_stubs(void) {
    if (preburst_gx_tev_stages() == 1)
        return 0;
    counts.stubs++;
    return 1;
}

extern "C" preburst_screen_vertex* preburst_strip_begin(int32_t family, const void* caller, const void* object,
                                                        int32_t gx_primitive, uint32_t count, uint32_t line_width) {
    open_count = 0;
    if (count == 0)
        return nullptr;
    const char* why = family < PREBURST_STRIP_PARTICLE || family > PREBURST_STRIP_FAN ? "a family it has not"
                      : !takes(gx_primitive)                                          ? "a primitive GX does not take"
                      : count > 65535                                                 ? "more than 65535 vertices"
                                                                                      : nullptr;
    if (why != nullptr) {
        if (counts.dropped++ == 0)
            SL_WARN("preburst.strip", "a draw of %u vertices of primitive 0x%02x is dropped: %s", count,
                    static_cast<unsigned>(gx_primitive), why);
        return nullptr;
    }
    {
        const HostScope scope;
        if (vertices.size() < count)
            vertices.resize(count);
    }
    std::memset(vertices.data(), 0, count * sizeof(preburst_screen_vertex));
    open_count = count;
    open_family = family;
    open_primitive = gx_primitive;
    open_width = line_width;
    open_owner = owner_of(family, caller, object);
    return vertices.data();
}

extern "C" void preburst_strip_end(void) {
    const uint32_t count = open_count;
    open_count = 0;
    if (count == 0)
        return;
    const sl_mat34* camera = nullptr;
    const sl_view view = preburst_view_draw(&camera);
    if (view.id == 0) {
        counts.dropped++;
        return;
    }
    const HostScope scope;
    const uint64_t id = sl_id_make(open_owner, ordinals[open_owner]++);
    int untextured = 0;
    const sl_result result =
        preburst_screen_draw_world(view, camera, id, open_width, open_primitive, vertices.data(), count, &untextured);
    counts.untextured += untextured != 0;
    if (result == SL_ERROR_BUSY) {
        counts.refused++;
        return;
    }
    if (result != SL_OK) {
        if (counts.dropped++ == 0)
            SL_WARN("preburst.strip", "a draw of %u vertices is dropped: %s", count, sl_result_string(result));
        return;
    }
    frame_ids.push_back(id);
    switch (open_family) {
    case PREBURST_STRIP_PARTICLE: counts.particle++; break;
    case PREBURST_STRIP_TRAIL: counts.trail++; break;
    case PREBURST_STRIP_LINE: counts.line++; break;
    default: counts.fan++; break;
    }
}

extern "C" void preburst_strip_frame_end(void) {
    const HostScope scope;
    ordinals.clear();
    last_ids.swap(frame_ids);
    frame_ids.clear();
}

extern "C" uint32_t preburst_strip_frame_ids(const uint64_t** out) {
    if (out != nullptr)
        *out = last_ids.data();
    return static_cast<uint32_t>(last_ids.size());
}

extern "C" void preburst_strip_get_counts(preburst_strip_counts* out) {
    if (out != nullptr)
        *out = counts;
}
