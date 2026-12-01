// SPDX-License-Identifier: GPL-3.0-or-later
// The game's scene as core's views (step 17a): the 3D in views of its own, in the frame before the 2D drawn after it,
// so core's effects find the scene before the first 2D view and widescreen widens it (preburst_seam.h, The scene's
// view). The state is the draws' (seam/screen.c), which the game's projection, viewport, scissor and scissor offset
// seams set, with the camera (set_camera_look_at) and the split screen's tile (set_split_viewport) kept here. The 3D
// draws that still reach GX's stubs count there (preburst_gx_draws); a view opens at the first sync that finds the
// count grown, and every setter of the view's state syncs before it changes it, so the view holds the state the draws
// were drawn in. A draw on the kits (seam/chunk.cpp, from step 17d) asks for the view it draws in by
// preburst_view_draw, which opens it as a GX draw's sync would.
//
// The views' ids come from core's counts by kind (sl_view_ids): each kind's views count from 0 in each frame, so a view
// keeps its id from frame to frame while the game draws the same kinds, and one the game adds or drops moves no other.
#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/fmt/gx/projection.h>
#include <sonar/math.h>
#include <sonar/render.h>

#include <limits.h>
#include <string.h>

// The game's EFB, 640 x 480 in each render mode it sets.
enum { frame_width = 640, frame_height = 480 };

// The views' tags (sl_view_ids_next): the kind in the low two bits, the tile above them, 0 for the whole screen.
enum { tag_clear = 0, tag_scene = 1 };

// The ids' owner: "preburst" in bytes.
#define PREBURST_VIEW_OWNER 0x7072656275727374ull

static sl_view_ids* ids;
static sl_mat34 camera = {{{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}}};
static uint32_t tile;   // 0 the whole screen, else the split screen's view + 1
static uint64_t synced; // preburst_gx_draws at the last sync
static int open;        // the frame's last view is a scene view of `shown`'s state
static sl_view_desc shown;
static sl_view shown_view; // its handle
static uint32_t shown_tile;
static int screen_drawn; // a screen draw came in this frame
static int32_t last_phase = INT32_MIN;
static preburst_view_counts counts;

// Whether two views of the scene show the same: their camera, rectangles, anchor and flags.
static int same_view(const sl_view_desc* a, const sl_view_desc* b) {
    return memcmp(&a->camera, &b->camera, sizeof a->camera) == 0 &&
           memcmp(&a->viewport, &b->viewport, sizeof a->viewport) == 0 &&
           memcmp(&a->scissor, &b->scissor, sizeof a->scissor) == 0 && a->anchor == b->anchor && a->flags == b->flags;
}

// Whether a view is a perspective view of the frame's size, moved or not, whose scissor holds its whole viewport: the
// scene as the in-game menu moves it to its side (TWindowCtrlScreen), as well as in its place. The character maker's
// preview is such a view too, moved by its own camera beside the maker's menu, so it is the menu's moved scene only
// while the menu has moved it (preburst_windows_scene_moved).
static int whole_scene(const sl_view_desc* d) {
    const sl_mat44* p = &d->camera.projection;
    const sl_viewport* v = &d->viewport;
    const sl_rect* s = &d->scissor;
    return (p->m[3][0] != 0.0f || p->m[3][1] != 0.0f || p->m[3][2] != 0.0f) && v->width == (float)frame_width &&
           v->height == (float)frame_height && (float)s->x <= v->x && (float)s->y <= v->y &&
           (float)s->x + (float)s->width >= v->x + v->width && (float)s->y + (float)s->height >= v->y + v->height;
}

// The anchor of a view of the whole screen. A view drawn in a window's or the radar's rectangle is tied to it
// (preburst_draw_tie, sl_view_tie_to_rect): the radar's map keeps to its box's corner at the HUD's scale. A tile of the
// split screen stretches, and so does the scene the in-game menu has moved to its side (whole_scene, while
// preburst_windows_scene_moved), whose backdrop stretches with it (TWindowCtrlScreen's override). Any other view takes
// sl_view_default_anchor's.
static void anchor_view(sl_view_desc* d) {
    float rect[4];
    int held = 0;
    if (preburst_draw_tie(rect, &held)) {
        sl_view_tie_to_rect(d, rect[0], rect[1], rect[2], rect[3], frame_width, frame_height);
        if (held)
            d->anchor = (sl_anchor)((uint32_t)d->anchor & ~(uint32_t)(SL_ANCHOR_TOP | SL_ANCHOR_BOTTOM));
        return;
    }
    const int moved = whole_scene(d) && preburst_windows_scene_moved();
    d->anchor = tile != 0 || moved ? SL_ANCHOR_STRETCH : sl_view_default_anchor(d, frame_width);
}

// The scene's view of the state the draws were drawn in.
static sl_view_desc scene_view(void) {
    const sl_ninja_screen_state* s = preburst_screen_state();
    sl_view_desc d = {SL_SIZE(sl_view_desc)};
    d.target = SL_TARGET_MAIN;
    d.camera.view = camera;
    sl_gx_projection_to_core(s->projection.m, s->orthographic, &d.camera.projection);
    // GX places the viewport and scissor at their coordinates less the offset, which the hardware keeps in steps of 2
    // pixels, as the Ninja kit takes it for the screen's views.
    const int32_t ox = s->scissor_offset_x & ~1, oy = s->scissor_offset_y & ~1;
    d.viewport = s->viewport;
    d.viewport.x -= (float)ox;
    d.viewport.y -= (float)oy;
    d.scissor = s->scissor;
    d.scissor.x -= ox;
    d.scissor.y -= oy;
    anchor_view(&d);
    return d;
}

// Opens the scene's view of the state the draws are drawn in, unless it is open: 1 when it is open.
static int open_scene(void) {
    // A draw after the copy goes to the next frame, as GX's goes to the EFB the copy cleared.
    preburst_frame_begin();
    sl_frame* frame = preburst_frame_open();
    if (frame == NULL)
        return 0;
    sl_view_desc d = scene_view();
    if (open && shown_tile == tile && same_view(&d, &shown))
        return 1;
    // The screen's open run goes before the scene's view, and its next draw makes a view of its own after it.
    preburst_screen_flush();
    d.id = sl_view_ids_next(ids, &d, tag_scene | tile << 2);
    const sl_view view = sl_frame_view(frame, &d);
    if (view.id == 0) {
        counts.refused++;
        open = 0;
        return 0;
    }
    shown = d;
    shown_view = view;
    shown_tile = tile;
    open = 1;
    counts.scenes++;
    counts.after_screen += screen_drawn != 0;
    counts.tiles += tile != 0;
    return 1;
}

void preburst_view_sync(void) {
    const uint64_t draws = preburst_gx_draws();
    if (draws == synced)
        return;
    synced = draws;
    open_scene();
}

sl_view preburst_view_draw(const sl_mat34** view) {
    preburst_gx_census_read(
        PREBURST_GX_CENSUS_BIT(PREBURST_GX_CENSUS_VIEWPORT) | PREBURST_GX_CENSUS_BIT(PREBURST_GX_CENSUS_SCISSOR) |
        PREBURST_GX_CENSUS_BIT(PREBURST_GX_CENSUS_OFFSET) | PREBURST_GX_CENSUS_BIT(PREBURST_GX_CENSUS_PROJECTION));
    // The GX draws since the last sync were drawn in the state the draws hold now, as no setter changed it since.
    synced = preburst_gx_draws();
    if (!open_scene())
        return (sl_view){0};
    *view = &shown.camera.view;
    return shown_view;
}

void preburst_view_screen(void) {
    preburst_view_sync();
    open = 0;
    screen_drawn = 1;
}

void preburst_view_frame_begin(sl_frame* frame, sl_view_desc* clear) {
    // Without memory for the counts, every id is 0, which core pairs by the view's place.
    if (ids == NULL)
        ids = sl_view_ids_create();
    sl_view_ids_begin(ids, PREBURST_VIEW_OWNER);
    open = 0;
    screen_drawn = 0;
    clear->id = sl_view_ids_next(ids, clear, tag_clear);
    const int32_t phase = preburst_phase_current();
    if (phase != last_phase) {
        last_phase = phase;
        sl_frame_snap_all(frame);
        counts.cuts++;
    }
}

void preburst_view_camera(const float view[3][4]) {
    preburst_view_sync();
    memcpy(camera.m, view, sizeof camera.m);
}

const sl_mat34* preburst_view_current_camera(void) { return &camera; }

void preburst_view_tile(int32_t views, int32_t view) {
    preburst_view_sync();
    tile = views > 1 && view >= 0 ? (uint32_t)view + 1 : 0;
}

void preburst_view_get_counts(preburst_view_counts* out) { *out = counts; }
