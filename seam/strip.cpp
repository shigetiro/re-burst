// SPDX-License-Identifier: GPL-3.0-or-later
// The 3D the game writes with GXBegin each frame, on sonarlib's Ninja kit (step 17i; preburst_seam.h, The game's 3D
// strips): its particle strips, trails, lines and fans. The overrides of the four functions that write them keep the
// game's arithmetic and write the vertices into the buffer here; each draw is one frame mesh in the scene's view
// (preburst_view_draw), drawn through the screen's seam in the draws' state (preburst_screen_draw_world), which is the
// only file that calls the kit. A strip of more than the state's one TEV stage, the telepipe's and the refraction's
// (step 17j), draws the same way, with the stages the TEV seams set (preburst_draw_tev_counts).
//
// A draw's key is its family and its vertices' address as an offset in the console's memory, which the game's heap
// gives the same from run to run, or 0 for vertices elsewhere, on the host's stack or heap, whose draws the count tells
// apart; its id is the game's object that draws it with that key and a count of the pair's draws in the frame
// (seam/objects.cpp, preburst_object_draw_id). The same strip of the same object so has the same id from frame to frame
// and from run to run, whatever the frame drew before it, and the presenter blends it with its last frame.
// The game's thread, one draw at a time.
#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/alloc.h>
#include <sonar/hash.h>
#include <sonar/kit/dolphin_os/dolphin_os.h>
#include <sonar/log.h>
#include <sonar/render.h>

#include <cstring>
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
uint64_t open_key;
std::vector<uint64_t> frame_ids, last_ids; // the draws' ids in this frame and the last, in their order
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

// The draw's key for its id (preburst_object_draw_id): the same in every run for the same family and vertices.
uint64_t key_of(int32_t family, const void* object) {
    uint64_t key[2] = {static_cast<uint64_t>(family), 0};
    if (preburst_heap_owns(object))
        key[1] = reinterpret_cast<uintptr_t>(object) - reinterpret_cast<uintptr_t>(sl_dolphin_os_memory_base());
    return sl_hash_xxh3(key, sizeof key, 0);
}

} // namespace

extern "C" preburst_screen_vertex* preburst_strip_begin(int32_t family, const void* object, int32_t gx_primitive,
                                                        uint32_t count, uint32_t line_width) {
    open_count = 0;
    if (count == 0 || preburst_distance_muted())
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
    open_key = key_of(family, object);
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
    const uint64_t id = preburst_object_draw_id(open_key);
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
    last_ids.swap(frame_ids);
    frame_ids.clear();
}

extern "C" uint32_t preburst_strip_frame_ids(const uint64_t** out) {
    if (out != nullptr)
        *out = last_ids.data();
    return static_cast<uint32_t>(last_ids.size());
}

extern "C" void preburst_strip_get_counts(preburst_strip_counts* out) {
    if (out == nullptr)
        return;
    *out = counts;
    out->tev = preburst_screen_tev_draws(); // the strips are the screen's only 3D draws
}
