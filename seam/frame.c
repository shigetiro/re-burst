// SPDX-License-Identifier: GPL-3.0-or-later
// The game's frame on sonarlib's render module (sonarlib's docs/steps/pso-14.md, The frame). The game opens a frame in
// begin_gx_frame and ends it in copy_efb_to_framebuffer (render/gjSystem.c), whose overrides call these. Until the
// draws reach core (steps 15 and 17), each frame holds one view: the whole frame, cleared to the copy clear color the
// game set, which is all the player sees.
#include "osp_seam.h"

#include <sonar/math.h>
#include <sonar/render.h>
#include <sonar/runtime.h>

#include <stddef.h>

// The frame being recorded, or NULL. Only the game's thread begins and ends frames.
static sl_frame* open_frame;

void osp_frame_begin(void) {
    if (open_frame != NULL)
        return;
    open_frame = sl_frame_begin();
    if (open_frame == NULL)
        return;
    uint8_t rgba[4];
    uint32_t depth;
    osp_gx_copy_clear(rgba, &depth);
    sl_view_desc view = {SL_SIZE(sl_view_desc)};
    view.target = SL_TARGET_MAIN;
    view.camera.view = sl_mat34_identity();
    view.camera.projection = sl_mat44_identity();
    // A zero viewport and scissor are the whole frame, at depths 0 to 1.
    view.flags = SL_VIEW_CLEAR_COLOR | SL_VIEW_CLEAR_DEPTH;
    // The game's copy clears the EFB's color with alpha, which the display never shows: the window's frame is opaque.
    view.clear_color = (sl_vec4){rgba[0] / 255.0f, rgba[1] / 255.0f, rgba[2] / 255.0f, 1.0f};
    view.clear_depth = (float)depth / 16777215.0f;
    (void)sl_frame_view(open_frame, &view);
}

void osp_frame_end(void) {
    if (open_frame == NULL)
        return;
    sl_frame* frame = open_frame;
    open_frame = NULL;
    (void)sl_frame_submit(frame);
}

void osp_frame_set_interval(int32_t interval) {
    (void)sl_clock_set_retraces_per_tick(interval < 1 ? 1u : (uint32_t)interval);
}
