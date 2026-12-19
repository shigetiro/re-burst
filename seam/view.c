// SPDX-License-Identifier: GPL-3.0-or-later
// The game's scene as core's views (step 17a): the 3D in views of its own, in the frame before the 2D drawn after it,
// so core's effects find the scene before the first 2D view and widescreen widens it (preburst_seam.h, The scene's
// view). The state is the draws' (seam/screen.c), which the game's projection, viewport, scissor and scissor offset
// seams set, with the camera (set_camera_look_at) and the split screen's tile (set_split_viewport) kept here. The 3D
// draws no seam draws are counted (preburst_draws_left); a view opens at the first sync that finds the count grown,
// and every setter of the view's state syncs before it changes it, so the view holds the state the draws were drawn
// in. A draw on the kits (seam/chunk.cpp, from step 17d) asks for the view it draws in by
// preburst_view_draw, which opens it as a GX draw's sync would.
//
// The views' ids come from core's counts by kind (sl_view_ids): each kind's views count from 0 in each frame, so a view
// keeps its id from frame to frame while the game draws the same kinds, and one the game adds or drops moves no other.
//
// The game's shadow pass (begin_shadow_map_pass to end_shadow_map_pass) draws its casters from its light into the
// EFB's top left and copies them to its shadow map, which the receivers then project onto the scene. Its views are
// marked SL_VIEW_SHADOW_MAP, in the light's view and laid out against the frame in its pixels: a clear's, where the
// casters draw over the EFB as the last copy cleared it, the casters', and the copy of the pass's last view to the
// shadow map's copy target (preburst_texture_copy_target), which clears what it copied as GXCopyTex does.
//
// The game's capture of the scene (capture_viewport_texture, every frame of a floor) copies the EFB as the 3D drawn so
// far left it, which the telepipe and the refractions then sample (step 17j). The 3D drawn after it goes in a view
// after the copied one, as the copy runs after its view's draws; the copy itself is recorded at the first draw that
// reads its texels (preburst_texture_watch), so a frame that reads none copies nothing. The console's copy runs every
// frame, so a draw may read it in a later frame: the motion blur's overlay draws the last frame's capture over the
// frame before the frame's own capture (TCameraCapturePass::render). From a frame with such a read on, until a frame
// without one, the capture is recorded at the frame's end when no draw read it, so the next frame's read finds it as
// the console's does; a read that finds a copy the host did not record, the first of them, draws nothing
// (preburst_view_capture_read).
#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/fmt/gx/projection.h>
#include <sonar/math.h>
#include <sonar/render.h>

#include <limits.h>
#include <string.h>

// The game's EFB, 640 x 480 in each render mode it sets.
enum { frame_width = 640, frame_height = 480 };

// The views' tags (sl_view_ids_next): the kind in the low two bits, the tile or subpass above them, 0 for the whole
// screen.
enum { tag_clear = 0, tag_scene = 1, tag_shadow = 2, tag_subpass = 3 };

// The ids' owner: "preburst" in bytes; and the owner of the views tied to the game's 2D, "pbtied" in bytes.
#define PREBURST_VIEW_OWNER 0x7072656275727374ull
#define PREBURST_TIED_VIEW_OWNER 0x0000706274696564ull

// The ids of the views of the screen and the scene; and those of the views tied to a rectangle of the game's 2D (the
// radar's map, a view in a window), counted apart: each anchor a tied view takes is a kind of its own, and kinds past
// the ids' count get no id (a view paired by its place), so the kinds the 2D's placement adds must never fill the count
// the scene's views are given their ids in.
static sl_view_ids *ids, *tied_ids;
static sl_mat34 camera = {{{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}}};
static uint32_t tile;   // 0 the whole screen, else the split screen's view + 1
static uint64_t synced; // preburst_draws_left at the last sync
static int open;        // the frame's last view is a scene view of `shown`'s state
static sl_view_desc shown;
static sl_view shown_view; // its handle
static uint32_t shown_tile;
static int screen_drawn; // a screen draw came in this frame
static int lights_given; // the frame's first scene view took the lights the game keeps as data
static int32_t last_phase = INT32_MIN;
static preburst_view_counts counts;
static int shadow_pass;        // the game's shadow pass is open
static int32_t subpass;        // 0 main scene, 1 render_shadows pre-pass (floor reflection), 2 live camera monitor
static sl_mat34 shadow_camera; // its light's view, world to eye
static sl_view shadow_last;    // the pass's last view, which its copy follows
// The game's last capture of the scene (preburst_view_capture): the view it copies while it is not recorded, its copy,
// the frame it was made in, and whether its copy target holds it.
static struct {
    sl_view view;
    sl_texture target;
    int32_t left;
    uint32_t top, width, height;
    uint64_t frame;
    int held;
} capture;
// The frames begun (preburst_view_frame_begin), and the last in which a draw read a capture of an earlier frame, or 0.
static uint64_t frames, late_read;

static int words_equal_u32(const void* a, const void* b, size_t bytes) {
    const uint32_t* wa = (const uint32_t*)a;
    const uint32_t* wb = (const uint32_t*)b;
    for (size_t i = 0; i < bytes / 4; ++i)
        if (wa[i] != wb[i])
            return 0;
    return 1;
}

// Whether two views of the scene show the same: their camera, rectangles, anchor and flags.
static int same_view(const sl_view_desc* a, const sl_view_desc* b) {
    return a->anchor == b->anchor && a->flags == b->flags && a->ui_scale == b->ui_scale &&
           a->ui_offset_x == b->ui_offset_x && a->ui_offset_y == b->ui_offset_y &&
           words_equal_u32(&a->tile, &b->tile, sizeof a->tile) &&
           words_equal_u32(&a->viewport, &b->viewport, sizeof a->viewport) &&
           words_equal_u32(&a->scissor, &b->scissor, sizeof a->scissor) &&
           words_equal_u32(&a->camera, &b->camera, sizeof a->camera);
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
// (preburst_draw_tie, sl_view_tie_to_rect) with the anchor, UI scale and offset the rectangle's 2D took: the radar's
// map keeps to its box's corner at the HUD's scale, and a view in a block of windows to the block's, at its scale. A
// tile of the split screen stretches, and so does the scene the in-game menu has moved to its side (whole_scene, while
// preburst_windows_scene_moved), whose backdrop stretches with it (TWindowCtrlScreen's override), its middle moved with
// the backdrop's edges: the shift, in clip x and y over w, added to its projection's first two rows as that much of the
// last. Any other view takes sl_view_default_anchor's.
static void anchor_view(sl_view_desc* d) {
    float rect[4];
    uint32_t anchor = 0;
    if (preburst_draw_tie(rect, &anchor)) {
        const sl_ninja_screen_state* s = preburst_screen_state();
        sl_view_tie_to_rect(d, rect[0], rect[1], rect[2], rect[3], frame_width, frame_height);
        d->anchor = (sl_anchor)anchor;
        d->ui_scale = s->ui_scale;
        d->ui_offset_x = s->ui_offset_x;
        d->ui_offset_y = s->ui_offset_y;
        d->tile = s->tile;
        return;
    }
    float shift[2];
    const int moved = whole_scene(d) && preburst_windows_scene_moved(shift);
    if (moved && tile == 0)
        for (int c = 0; c < 4; c++) {
            d->camera.projection.m[0][c] += shift[0] * d->camera.projection.m[3][c];
            d->camera.projection.m[1][c] += shift[1] * d->camera.projection.m[3][c];
        }
    d->anchor = tile != 0 || moved ? SL_ANCHOR_STRETCH : sl_view_default_anchor(d, frame_width);
}

// The scene's view of the state the draws were drawn in.
static sl_view_desc scene_view(void) {
    const sl_ninja_screen_state* s = preburst_screen_state();
    sl_view_desc d = {SL_SIZE(sl_view_desc)};
    d.target = SL_TARGET_MAIN;
    d.camera.view = shadow_pass ? shadow_camera : camera;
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
    if (shadow_pass) { // the shadow map's pixels, which its copy reads where the frame has them
        d.flags = SL_VIEW_SHADOW_MAP;
        d.anchor = SL_ANCHOR_CENTER;
    } else {
        anchor_view(&d);
    }
    return d;
}

// The tag of the views of the pass open: the shadow map's in the game's shadow pass, a pre-scene subpass's, else the
// scene's of the tile.
static uint32_t pass_tag(void) {
    if (shadow_pass)
        return (uint32_t)tag_shadow;
    if (subpass > 0)
        return (uint32_t)tag_subpass | (uint32_t)subpass << 2;
    return tag_scene | tile << 2;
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
    d.id = sl_view_ids_next((d.flags & SL_VIEW_2D) ? tied_ids : ids, &d, pass_tag());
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
    if (shadow_pass) {
        shadow_last = view;
        return 1;
    }
    counts.scenes++;
    counts.after_screen += screen_drawn != 0;
    counts.tiles += tile != 0;
    if (!lights_given && subpass == 0) { // in the main scene's world, not a mirrored or monitor pre-pass
        lights_given = 1;
        preburst_scene_lights_give(frame, view);
    }
    return 1;
}

void preburst_view_sync(void) {
    const uint64_t draws = preburst_draws_left();
    if (draws == synced)
        return;
    synced = draws;
    open_scene();
}

sl_view preburst_view_draw(const sl_mat34** view) {
    // The draws left since the last sync were drawn in the state the draws hold now, as no setter changed it since.
    synced = preburst_draws_left();
    if (!open_scene())
        return (sl_view){0};
    *view = &shown.camera.view;
    return shown_view;
}

uint32_t preburst_view_pass(void) {
    const uint32_t tag = pass_tag();
    return tag == tag_scene ? 0 : tag;
}

void preburst_view_shadow_begin(const float light_view[3][4]) {
    preburst_view_sync();
    open = 0;
    preburst_frame_begin();
    sl_frame* frame = preburst_frame_open();
    if (frame == NULL)
        return;
    preburst_screen_flush();
    memcpy(shadow_camera.m, light_view, sizeof shadow_camera.m);
    shadow_pass = 1;
    // The EFB the casters draw over: the last copy's clear, alpha and all, in the shadow map's square, which the
    // casters' scissor (1 to 254) leaves at its edges.
    uint8_t rgba[4];
    uint32_t depth;
    preburst_copy_clear(rgba, &depth);
    sl_view_desc d = scene_view();
    d.viewport = (sl_viewport){0.0f, 0.0f, 256.0f, 256.0f, 0.0f, 1.0f};
    d.scissor = (sl_rect){0, 0, 256, 256};
    d.flags |= SL_VIEW_CLEAR_COLOR | SL_VIEW_CLEAR_DEPTH;
    d.clear_color = (sl_vec4){rgba[0] / 255.0f, rgba[1] / 255.0f, rgba[2] / 255.0f, rgba[3] / 255.0f};
    d.clear_depth = (float)depth / 16777215.0f;
    d.id = sl_view_ids_next(ids, &d, tag_shadow);
    shadow_last = sl_frame_view(frame, &d);
    if (shadow_last.id == 0)
        counts.refused++;
    counts.shadow_passes++;
}

void preburst_view_shadow_end(const void* texels, uint32_t width, uint32_t height, uint32_t format) {
    preburst_view_sync();
    open = 0;
    const int was_open = shadow_pass;
    shadow_pass = 0;
    sl_frame* frame = preburst_frame_open();
    if (!was_open || frame == NULL || shadow_last.id == 0)
        return;
    const sl_texture target = preburst_texture_copy_target(texels, width, height, format);
    if (target.id == 0)
        return;
    uint8_t rgba[4];
    uint32_t depth;
    preburst_copy_clear(rgba, &depth);
    sl_copy_desc c = {SL_SIZE(sl_copy_desc)};
    c.view = shadow_last;
    c.source = (sl_rect){0, 0, width, height};
    c.texture = target;
    c.format = SL_COPY_RA4;
    c.flags = SL_COPY_FLAG_INTENSITY | SL_COPY_FLAG_CLEAR_COLOR | SL_COPY_FLAG_CLEAR_DEPTH;
    // The EFB the copy clears is the scene's from here, whose alpha the display never shows: the window's frame is
    // opaque, as the frame's clear makes it (seam/frame.c).
    c.clear_color = (sl_vec4){rgba[0] / 255.0f, rgba[1] / 255.0f, rgba[2] / 255.0f, 1.0f};
    c.clear_depth = (float)depth / 16777215.0f;
    if (sl_frame_copy(frame, &c) == SL_OK)
        counts.shadow_copies++;
}

static uint32_t capture_columns(uint32_t width) {
    if (tile != 0)
        return width;
    const float w = sl_render_get_widening();
    if (!(w > 1.0f))
        return width;
    uint32_t cols = (uint32_t)((float)width * w + 0.5f);
    if ((cols - width) & 1u)
        cols++;
    return cols > width ? cols : width;
}

// The copy of the scene's view `view` to target, the width x height pixels at left, top of the frame, in RGB565 as the
// game's captures copy it; with clear, the view's color and depth cleared after it, as GXCopyTex clears. 1 when core
// took it.
static int record_capture(sl_view view, sl_texture target, int32_t left, uint32_t top, uint32_t width, uint32_t height,
                          int32_t clear) {
    sl_frame* frame = preburst_frame_open();
    if (frame == NULL)
        return 0;
    sl_copy_desc c = {SL_SIZE(sl_copy_desc)};
    c.view = view;
    c.source = (sl_rect){left, (int32_t)top, width, height};
    c.texture = target;
    c.format = SL_COPY_RGB565;
    if (clear) {
        uint8_t rgba[4];
        uint32_t depth;
        preburst_copy_clear(rgba, &depth);
        c.flags = SL_COPY_FLAG_CLEAR_COLOR | SL_COPY_FLAG_CLEAR_DEPTH;
        // As the shadow pass's copy: the display never shows the EFB's alpha, so the frame stays opaque.
        c.clear_color = (sl_vec4){rgba[0] / 255.0f, rgba[1] / 255.0f, rgba[2] / 255.0f, 1.0f};
        c.clear_depth = (float)depth / 16777215.0f;
    }
    if (sl_frame_copy(frame, &c) != SL_OK)
        return 0;
    counts.capture_copies++;
    return 1;
}

static void capture_scene(const void* texels, int32_t left, uint32_t top, uint32_t width, uint32_t height,
                          uint32_t format, int32_t clear) {
    preburst_view_sync();
    if (shadow_pass)
        return;
    counts.captures++;
    // The texels hold this copy from here on, which their copy target holds once it is recorded.
    capture.view = (sl_view){0};
    capture.frame = frames;
    capture.held = 0;
    // The scene drawn so far is the copy's: the view open now, made for the copy when none is.
    if (!open_scene())
        return;
    const sl_texture target = preburst_texture_copy_target(texels, width, height, format);
    open = 0; // the 3D drawn after the copy, which it does not hold, goes in a view after it
    if (target.id == 0)
        return;
    capture.target = target;
    capture.left = left;
    capture.top = top;
    capture.width = width;
    capture.height = height;
    preburst_texture_watch(texels);
    if (clear) { // the clear changes the frame whether or not a draw reads the copy
        capture.held = record_capture(shown_view, target, left, top, width, height, 1);
        return;
    }
    capture.view = shown_view;
}

void preburst_view_capture(const void* texels, uint32_t left, uint32_t top, uint32_t width, uint32_t height,
                           uint32_t format, int32_t clear) {
    capture_scene(texels, (int32_t)left, top, width, height, format, clear);
}

void preburst_view_capture_wide(const void* texels, uint32_t width, uint32_t height, uint32_t format, int32_t clear) {
    const uint32_t cols = capture_columns(width);
    const int32_t left = -((int32_t)(cols - width) / 2);
    capture_scene(texels, left, 0, cols, height, format, clear);
}

float preburst_view_capture_aspect(float aspect) {
    if (tile != 0)
        return aspect;
    return aspect * ((float)capture_columns(frame_width) / (float)frame_width);
}

void preburst_view_capture_offset(float* x, float* y) {
    float shift[2];
    if (tile == 0 && preburst_windows_scene_moved(shift)) {
        const float w = (float)capture_columns(frame_width) / (float)frame_width;
        *x -= 0.5f * shift[0] / w;
        *y += 0.5f * shift[1];
    }
}

int preburst_view_capture_read(void) {
    if (capture.frame != frames)
        late_read = frames;
    if (capture.view.id != 0) {
        capture.held =
            record_capture(capture.view, capture.target, capture.left, capture.top, capture.width, capture.height, 0);
        capture.view = (sl_view){0};
    }
    return capture.held;
}

void preburst_view_frame_end(void) {
    // A capture no draw read, while draws read the captures of earlier frames: recorded for the next frame's draws.
    if (capture.view.id != 0 && late_read != 0 && late_read + 1 >= frames)
        capture.held =
            record_capture(capture.view, capture.target, capture.left, capture.top, capture.width, capture.height, 0);
    capture.view = (sl_view){0};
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
    if (tied_ids == NULL)
        tied_ids = sl_view_ids_create();
    sl_view_ids_begin(ids, PREBURST_VIEW_OWNER);
    sl_view_ids_begin(tied_ids, PREBURST_TIED_VIEW_OWNER);
    open = 0;
    subpass = 0;
    screen_drawn = 0;
    lights_given = 0;
    frames++;
    capture.view = (sl_view){0}; // a copy not recorded by the last frame's end is dropped, its target not holding it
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
    const uint32_t next_tile = views > 1 && view >= 0 ? (uint32_t)view + 1 : 0;
    if (next_tile != tile)
        preburst_distance_tile();
    tile = next_tile;
    if (views == 2 && view >= 0 && view < 2)
        preburst_screen_set_tile(0, view == 0 ? 0 : 240, 640, 240, tile);
    else if (views == 3 && view >= 0 && view < 3)
        preburst_screen_set_tile(view == 2 ? 160 : 320 * (view % 2), 240 * (view / 2), 320, 240, tile);
    else if (views == 4 && view >= 0 && view < 4)
        preburst_screen_set_tile(320 * (view % 2), 240 * (view / 2), 320, 240, tile);
    else
        preburst_screen_set_tile(0, 0, 0, 0, 0);
}

int32_t preburst_view_subpass(int32_t kind) {
    preburst_view_sync();
    const int32_t prev = subpass;
    if (kind != prev) {
        open = 0;
        subpass = kind > 0 ? kind : 0;
    }
    return prev;
}

void preburst_view_get_counts(preburst_view_counts* out) { *out = counts; }
