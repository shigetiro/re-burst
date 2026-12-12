// SPDX-License-Identifier: GPL-3.0-or-later
// The game's frame on sonarlib's render module. The game opens a frame in begin_gx_frame and ends it in
// copy_efb_to_framebuffer (render/gjSystem.c), whose overrides call these. As on GX, whose copy clears the EFB for
// whatever is drawn next, a draw with no frame open opens the next one (seam/screen.c), and so does a copy with none
// open, which shows the cleared frame. Each frame begins with a view of the whole frame, cleared to the copy clear
// color the game set; the scene's views (seam/view.c) and the screen's draws follow it. With the goldens on,
// each submitted frame is handed to them with its keys: the main loop's phase, the frame's number and the game's tick,
// actor_frame_tick, which the main loop adds one to after each update and which the original's memory holds as well,
// so a scene Dolphin's run also finds keys on it (sonarlib's sl-capture dolphin --watch). A measured run's frames are
// handed to it after the submit (preburst_frame_on_submit).
#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/dev/goldens.h>
#include <sonar/math.h>
#include <sonar/render.h>
#include <sonar/runtime.h>

#include <stdatomic.h>
#include <stddef.h>

// The frame being recorded, or NULL. Only the game's thread begins and ends frames.
static sl_frame* open_frame;
// The frames submitted, read by any thread; whether the goldens take them.
static _Atomic uint64_t submitted;
static int goldens;
// What is called after each submit (preburst_frame_on_submit), or NULL.
static void (*on_submit)(void);
// The game's tick (player/LocalClientId.cpp).
extern int32_t actor_frame_tick;

void preburst_frame_begin(void) {
    if (open_frame != NULL)
        return;
    open_frame = sl_frame_begin();
    if (open_frame == NULL)
        return;
    sl_render_hold_begin();
    uint8_t rgba[4];
    uint32_t depth;
    preburst_copy_clear(rgba, &depth);
    sl_view_desc view = {SL_SIZE(sl_view_desc)};
    view.target = SL_TARGET_MAIN;
    view.camera.view = sl_mat34_identity();
    view.camera.projection = sl_mat44_identity();
    // A zero viewport and scissor are the whole frame, at depths 0 to 1. Stretched, so a display wider than the
    // console's has its added columns cleared to the game's color, as the jsys kit's display clears them.
    view.flags = SL_VIEW_CLEAR_COLOR | SL_VIEW_CLEAR_DEPTH;
    view.anchor = SL_ANCHOR_STRETCH;
    // Its id is the clear's kind's first in the frame (seam/view.c), the same each frame.
    preburst_view_frame_begin(open_frame, &view);
    // The game's copy clears the EFB's color with alpha, which the display never shows: the window's frame is opaque.
    view.clear_color = (sl_vec4){rgba[0] / 255.0f, rgba[1] / 255.0f, rgba[2] / 255.0f, 1.0f};
    view.clear_depth = (float)depth / 16777215.0f;
    (void)sl_frame_view(open_frame, &view);
    // The objects that began before their first draw opened the frame own its draws from here (seam/objects.cpp).
    preburst_object_frame_begin(open_frame);
}

void preburst_frame_end(void) {
    // The 3D drawn since the last sync has its view, which opens the frame when nothing else did.
    preburst_view_sync();
    // A copy with nothing drawn since the last shows the EFB that copy cleared.
    preburst_frame_begin();
    if (open_frame != NULL) {
        preburst_view_frame_end();
        preburst_chunk_frame_end();
        preburst_strip_frame_end();
        preburst_screen_frame_end();
        preburst_lights_frame_end();
        sl_frame* frame = open_frame;
        preburst_object_frame_end(frame);
        open_frame = NULL;
        (void)sl_frame_submit(frame);
        sl_render_hold_end();
        const uint64_t number = atomic_fetch_add(&submitted, 1) + 1;
        if (goldens) {
            const sl_goldens_key keys[] = {{"phase", (uint32_t)preburst_phase_current()},
                                           {"frame", (uint32_t)number},
                                           {"tick", (uint32_t)actor_frame_tick}};
            const sl_goldens_rect shown = {0, 0, 640, 480};
            // A capture that fails stops the captures, and the adapter's serve reports it.
            (void)sl_goldens_frame(keys, 3, &shown);
        }
        if (on_submit != NULL)
            on_submit();
    }
    // The next frame's draws all see the settings this frame's end left, which a capture or a window's frame applies
    // as it begins (seam/distance.cpp): the game draws its scene before its render tick, so a read there was a frame
    // late.
    preburst_distance_frame();
    preburst_models_frame();
}

void preburst_frame_goldens(void) { goldens = 1; }

void preburst_frame_on_submit(void (*submitted)(void)) { on_submit = submitted; }

uint64_t preburst_frame_count(void) { return atomic_load(&submitted); }

sl_frame* preburst_frame_open(void) { return open_frame; }

void preburst_frame_set_interval(int32_t interval) {
    (void)sl_clock_set_retraces_per_tick(interval < 1 ? 1u : (uint32_t)interval);
}

void preburst_frame_wait(void) { (void)sl_tick_wait(NULL); }
