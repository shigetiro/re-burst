// SPDX-License-Identifier: GPL-3.0-or-later
// The game's objects as the owners of their draws' ids (preburst_seam.h, The game's objects), on core's keyed owners
// (sonar/render/frame.h, sl_owner_begin_keyed). The game's walks mark each object's draw
// (override/TObject_render_nodes.cpp, TObject_render_deferred_nodes.cpp, TObject_render_shadows_for_each_node.cpp) and
// its end (override/TObject__TObject.cpp); the seams that give the kits ids (seam/chunk.cpp, seam/strip.cpp,
// seam/lights.c) take them here, so that a draw's id is core's of its object, its own key (the model or the strip it
// draws) and a count of that pair's draws in the frame. A draw so pairs with the same object's draw of the last frame
// whatever else the frame drew before it, and an object that ends and another made at its address never pair.
//
// An object is its address as an offset in the console's memory, which the game's heap gives the same from run to run;
// one outside it, in the program's own data, its offset from this file's code, which the program keeps wherever it is
// loaded. The game's thread.
#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/hash.h>
#include <sonar/kit/dolphin_os/dolphin_os.h>
#include <sonar/render.h>

namespace {

// Where an object lies, the same in every run: its offset in the console's memory, or with the top bit set its
// offset from this file's code.
uint64_t place_of(const void* object) {
    const uintptr_t at = reinterpret_cast<uintptr_t>(object);
    if (preburst_heap_owns(object))
        return at - reinterpret_cast<uintptr_t>(sl_dolphin_os_memory_base());
    return (at - reinterpret_cast<uintptr_t>(&preburst_object_begin)) | 1ull << 63;
}

// The objects open, innermost last, as their places; deeper than `kept`, past the depth core keeps owners to
// (sl_render_desc's max_owner_depth, 16 here), they are counted as open and kept as none. A frame opens at its first
// draw (seam/frame.c), after the objects that draw it began, and ends at a copy, where objects may still be open: the
// first `begun` are core's owners in the frame open, which begins the rest when it opens and ends them all at its end.
constexpr uint32_t kept = 64;
uint64_t open_places[kept];
uint32_t open_count;
uint32_t begun;

uint64_t open_place(uint32_t index) { return index < kept ? open_places[index] : 0; }

void push_owner(uint64_t id) {
    if (open_count < kept)
        open_places[open_count] = id;
    ++open_count;
    if (sl_frame* frame = preburst_frame_open())
        preburst_object_frame_begin(frame);
}

} // namespace

extern "C" void preburst_object_begin(const void* object) { push_owner(place_of(object)); }

extern "C" void preburst_object_begin_part(const void* object, uint64_t part) {
    const uint64_t key[2] = {place_of(object), part};
    // Bit 62 set and bit 63 clear keeps part owners disjoint from console heap offsets (00) and program data (10).
    const uint64_t id = (sl_hash_xxh3(key, sizeof key, 0x50415254ull) & ~(3ull << 62)) | (1ull << 62);
    push_owner(id);
}

extern "C" void preburst_object_end(void) {
    if (open_count == 0)
        return;
    --open_count;
    if (begun > open_count) {
        begun = open_count;
        sl_owner_end(preburst_frame_open());
    }
}

extern "C" void preburst_object_frame_begin(sl_frame* frame) {
    for (; begun < open_count; ++begun)
        sl_owner_begin_keyed(frame, open_place(begun));
}

extern "C" void preburst_object_frame_end(sl_frame* frame) {
    for (; begun > 0; --begun)
        sl_owner_end(frame);
}

extern "C" void preburst_object_gone(const void* object) { (void)sl_owner_retire(place_of(object)); }

// A draw's key in another pass than the whole screen's scene is mixed with the pass's tag: the game's walks mark an
// object in its shadow pass as in its scene (TObject_render_shadows_for_each_node.cpp), and the shadow pass draws it in
// some frames and not in others (TObjEnemy::render_shadows behind its actor's flag), so with one count of the pair's
// draws a scene draw would pair with the last frame's shadow pass draw, in the light's view, whenever the pass left
// the object out of one of the two frames. Each split screen tile counts its draws apart as well.
extern "C" uint64_t preburst_object_draw_id(uint64_t key) {
    if (const uint32_t pass = preburst_view_pass())
        key ^= pass * 0x9E3779B97F4A7C15ull;
    return sl_owner_id(preburst_frame_open(), key);
}

extern "C" uint64_t preburst_object_open(void) { return open_count ? open_place(open_count - 1) : 0; }
