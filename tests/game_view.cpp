// The scene's views (seam/view.c, step 17a) on the null sink, through the game's own camera seams where the test can
// call them: set_split_viewport and set_fullscreen_viewport for the tiles and set_camera_look_at for the camera, and
// the draws' seams for the projection, viewport and scissor, as the game's overrides call them. A 3D draw is one the
// seams leave undrawn (preburst_draw_left), which the view counts as any; a 2D draw is a triangle through the screen's
// seam. Each frame ends as the game's copy ends it, and the present's resolved views are read back. Each check runs in
// a process of its own, as the seams' state lives for the program: view_clear_stretch, view_scene_before_2d,
// view_ids_stable, view_split_tiles, view_hor_plus, view_no_empty, view_shadow_map, view_capture_rect, view_pass_ids,
// view_hud_anchors, view_particles_unordered and view_project_sdk (preburst_view_*).
#include "types.h"
#include "pso/camera/TCameraCtrl.h"
#include "ginja/GinjaView.h"
#include "ginja/RenderSbssGlobals.h"
#include "pso/system/MainPhase.h"
#include "pso/system/MainPhaseState.h"
#include "pso/system/THeap.h"
#include "pso/system/task/TMainTask.h"
#include "ginja/ScreenQuadDraw.h"
#include "pso/ui/hud/TLoadingCur.h"
#include "pso/ui/window/TWindowCtrlMain.h"
#include "pso/ui/window/WindowLayout.h"
#include "pso/ui/window/WindowLayoutRecord.h"
#include <dolphin/gx.h>
#include <dolphin/mtx.h>

#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/dev/render.h>
#include <sonar/render.h>
#include <sonar/sonar.h>

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("game_view.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

// A 640 x 480 frame on the null sink, at the display's aspect asked.
bool start(uint32_t aspect_width = 0, uint32_t aspect_height = 0) {
    sl_init_desc init{};
    init.struct_size = sizeof init;
    init.app_name = "preburst_view";
    init.log_level = SL_LOG_ERROR;
    init.flags = SL_INIT_NO_LOG_FILE;
    if (sl_init(&init) != SL_OK)
        return false;
    sl_render_desc desc{};
    desc.struct_size = sizeof desc;
    desc.sink = SL_RENDER_SINK_NULL;
    desc.width = 640;
    desc.height = 480;
    desc.aspect_width = aspect_width;
    desc.aspect_height = aspect_height;
    desc.max_views = 64; // the port's (adapter/preburst_port.c)
    desc.flags = SL_RENDER_HASH_FRAMES;
    return sl_render_init(&desc) == SL_OK;
}

int finish(const char* name) {
    sl_shutdown();
    if (failures == 0)
        std::printf("preburst_%s: passed\n", name);
    return failures != 0;
}

// GX's perspective, as C_MTXPerspective makes it, 60 degrees high at 4:3 from 1 to 21000, and an orthographic
// projection of the frame's pixels.
void perspective() {
    const float n = 1.0f, f = 21000.0f, y = 1.7320508f, x = y / (4.0f / 3.0f);
    float m[4][4] = {{x, 0, 0, 0}, {0, y, 0, 0}, {0, 0, -n / (f - n), -(f * n) / (f - n)}, {0, 0, -1, 0}};
    preburst_draw_projection(m, 0);
}
void orthographic() {
    float m[4][4] = {{2.0f / 640, 0, 0, -1}, {0, -2.0f / 480, 0, 1}, {0, 0, 1, -1}, {0, 0, 0, 1}};
    preburst_draw_projection(m, 1);
}
void whole_screen() {
    preburst_draw_viewport(0, 0, 640, 480, 0, 1);
    preburst_draw_scissor(0, 0, 640, 480);
    preburst_draw_scissor_offset(0, 0);
}

void draw_3d() { preburst_draw_left(); }

// A small triangle in the frame's pixels, which the screen draws as the game's 2D.
void draw_2d() {
    orthographic();
    preburst_screen_vertex* v = preburst_screen_begin(0x90, 3);
    if (v == nullptr) {
        CHECK(!"the screen took the draw");
        return;
    }
    const float xy[3][2] = {{10, 10}, {40, 10}, {10, 40}};
    for (int i = 0; i < 3; i++) {
        v[i].position[0] = xy[i][0];
        v[i].position[1] = xy[i][1];
        preburst_screen_color(&v[i], 0xFFFFFFFFu);
    }
    preburst_screen_end();
}

// The camera, through the game's seam, which writes the look-at into *current_matrix.
GC_Mtx camera_matrix;
void look(float x) {
    current_matrix = &camera_matrix;
    const Vec eye = {x, 10.0f, 50.0f}, target = {0.0f, 0.0f, 0.0f}, up = {0.0f, 1.0f, 0.0f};
    set_camera_look_at(&eye, &target, &up);
}

// The frame ended as the game's copy ends it, and its views as the present resolved them.
std::vector<sl_view_desc> end_frame() {
    preburst_frame_end();
    sl_resolved_frame r{};
    if (sl_render_present_resolved(1.0f, &r) != SL_OK) {
        CHECK(!"sl_render_present_resolved");
        return {};
    }
    return std::vector<sl_view_desc>(r.views, r.views + r.view_count);
}

bool is_2d(const sl_view_desc& v) { return (v.flags & SL_VIEW_2D) != 0; }
bool in_perspective(const sl_view_desc& v) { return v.camera.projection.m[3][2] != 0.0f; }

// The effects' point and the scene view core's effects read (sonarlib's docs/rendering.md, Bloom and ambient
// occlusion): before the first 2D view after one that is not, and the last view before it that is not 2D and is in
// perspective; -1 for none.
int scene_of(const std::vector<sl_view_desc>& views) {
    int scene = -1;
    bool seen = false;
    for (size_t i = 0; i < views.size(); i++) {
        if (!is_2d(views[i])) {
            seen = true;
            if (in_perspective(views[i]))
                scene = (int)i;
        } else if (seen) {
            break;
        }
    }
    return scene;
}

std::vector<uint64_t> ids_of(const std::vector<sl_view_desc>& views) {
    std::vector<uint64_t> ids;
    for (const sl_view_desc& v : views)
        ids.push_back(v.id);
    return ids;
}

bool distinct(const std::vector<uint64_t>& ids) {
    for (size_t i = 0; i < ids.size(); i++)
        for (size_t j = i + 1; j < ids.size(); j++)
            if (ids[i] == ids[j])
                return false;
    return true;
}

bool same_rect(const sl_viewport& v, float x, float y, float w, float h) {
    return v.x == x && v.y == y && v.width == w && v.height == h;
}
bool same_rect(const sl_rect& s, int32_t x, int32_t y, uint32_t w, uint32_t h) {
    return s.x == x && s.y == y && s.width == w && s.height == h;
}

} // namespace

// The clear's view is the frame's first, stretched across a wider display, and keeps its id from frame to frame, with
// and without a scene after it.
int preburst_check_view_clear_stretch() {
    if (!start())
        return 1;
    uint64_t id = 0;
    for (int frame = 0; frame < 4; frame++) {
        if (frame >= 2) {
            whole_screen();
            perspective();
            draw_3d();
        }
        const std::vector<sl_view_desc> views = end_frame();
        CHECK(views.size() == (frame >= 2 ? 2u : 1u));
        if (views.empty())
            continue;
        const sl_view_desc& clear = views[0];
        CHECK(clear.anchor == SL_ANCHOR_STRETCH);
        CHECK((clear.flags & (SL_VIEW_CLEAR_COLOR | SL_VIEW_CLEAR_DEPTH)) ==
              (SL_VIEW_CLEAR_COLOR | SL_VIEW_CLEAR_DEPTH));
        CHECK(clear.id != 0);
        if (frame == 0)
            id = clear.id;
        CHECK(clear.id == id);
    }
    return finish("view_clear_stretch");
}

// A 3D draw, then a 2D one: the scene's view comes between the clear's and the 2D's, in the camera's view and the
// game's perspective, so the effects' point is before the 2D and its scene is the scene's view. 3D drawn after the 2D
// in the same frame takes a view after it, which the counts show as drawn after the screen.
int preburst_check_view_scene_before_2d() {
    if (!start())
        return 1;
    whole_screen();
    look(5.0f);
    perspective();
    draw_3d();
    draw_2d();
    std::vector<sl_view_desc> views = end_frame();
    CHECK(views.size() == 3);
    if (views.size() == 3) {
        CHECK(!is_2d(views[1]) && in_perspective(views[1]));
        CHECK(is_2d(views[2]));
        CHECK(scene_of(views) == 1);
        CHECK(std::memcmp(views[1].camera.view.m, camera_matrix, sizeof camera_matrix) == 0);
        CHECK(views[1].camera.projection.m[1][1] == 1.7320508f);
        CHECK(views[1].id != 0 && views[1].id != views[0].id && views[1].id != views[2].id);
    }
    preburst_view_counts counts{};
    preburst_view_get_counts(&counts);
    CHECK(counts.scenes == 1 && counts.after_screen == 0 && counts.refused == 0);

    // 3D, 2D, 3D, 2D: the second scene's view follows the first 2D view and is counted as after the screen.
    whole_screen();
    perspective();
    draw_3d();
    draw_2d();
    perspective();
    draw_3d();
    draw_2d();
    views = end_frame();
    CHECK(views.size() == 5);
    if (views.size() == 5) {
        CHECK(!is_2d(views[1]) && is_2d(views[2]) && !is_2d(views[3]) && is_2d(views[4]));
        CHECK(scene_of(views) == 1);
    }
    preburst_view_get_counts(&counts);
    CHECK(counts.scenes == 3 && counts.after_screen == 1);
    return finish("view_scene_before_2d");
}

// The same kinds give the same ids from frame to frame: two scenes of two cameras around a 2D draw, and an
// orthographic 3D view (a radar's) the game adds in front of them in one frame moves none of their ids. Nor do views
// tied to the game's 2D (preburst_draw_anchor_window), each of whose anchors is a kind of its own: in another frame,
// sixteen of them, in perspective and orthographic at eight anchors, as many kinds as the ids count, each with an id.
int preburst_check_view_ids_stable() {
    if (!start())
        return 1;
    std::vector<uint64_t> first;
    for (int frame = 0; frame < 5; frame++) {
        whole_screen();
        if (frame == 2) {
            orthographic();
            draw_3d();
        }
        const size_t tied = frame == 4 ? 16 : 0;
        for (size_t i = 0; i < tied / 2; i++) {
            const int place = (int)i < 4 ? (int)i : (int)i + 1; // every third of the frame but its middle
            const float at[2] = {280.0f * (float)(place % 3), 200.0f * (float)(place / 3)}, size[2] = {80.0f, 80.0f};
            preburst_draw_anchor_window(at, size);
            preburst_draw_scissor((uint32_t)at[0], (uint32_t)at[1], 80, 80);
            perspective();
            draw_3d();
            orthographic();
            draw_3d();
        }
        if (tied != 0) {
            preburst_draw_anchor(0);
            whole_screen();
        }
        look(5.0f);
        perspective();
        draw_3d();
        draw_2d();
        look(-5.0f);
        perspective();
        draw_3d();
        draw_2d();
        std::vector<uint64_t> ids = ids_of(end_frame());
        CHECK(ids.size() == (frame == 2 ? 6u : 5u + tied));
        CHECK(distinct(ids));
        for (uint64_t id : ids)
            CHECK(id != 0);
        if (frame == 2 && ids.size() == 6)
            ids.erase(ids.begin() + 1); // the radar's
        if (tied != 0 && ids.size() == 5 + tied)
            ids.erase(ids.begin() + 1, ids.begin() + 1 + (std::ptrdiff_t)tied);
        if (frame == 0)
            first = ids;
        CHECK(ids == first);
    }
    return finish("view_ids_stable");
}

// Two, three and four views: each tile a view of its own, stretched, with its id, and the console's rectangles less
// the scissor offset, in the order set_split_viewport sets them; the same ids the next frame. The full screen after
// them takes the whole screen's view again.
int preburst_check_view_split_tiles() {
    if (!start())
        return 1;
    struct Tile {
        float vx, vy, vw, vh;
        int32_t sx, sy;
        uint32_t sw, sh;
    };
    const Tile two[] = {{0, -106, 640, 480, 0, 0, 640, 240}, {0, 124, 640, 480, 0, 240, 640, 240}};
    const Tile three[] = {{0, 0, 320, 240, 0, 0, 320, 240},
                          {320, 0, 320, 240, 320, 0, 320, 240},
                          {160, 240, 320, 240, 160, 240, 320, 240}};
    const Tile four[] = {{0, 0, 320, 240, 0, 0, 320, 240},
                         {320, 0, 320, 240, 320, 0, 320, 240},
                         {0, 240, 320, 240, 0, 240, 320, 240},
                         {320, 240, 320, 240, 320, 240, 320, 240}};
    const struct {
        int32_t views;
        const Tile* tiles;
    } layouts[] = {{2, two}, {3, three}, {4, four}};
    std::vector<uint64_t> all;
    for (const auto& layout : layouts) {
        std::vector<uint64_t> ids;
        for (int frame = 0; frame < 2; frame++) {
            for (int32_t v = 0; v < layout.views; v++) {
                TCameraCtrl::set_split_viewport(layout.views, v);
                look((float)v);
                perspective();
                draw_3d();
            }
            TCameraCtrl::set_fullscreen_viewport();
            whole_screen();
            perspective();
            draw_3d();
            const std::vector<sl_view_desc> views = end_frame();
            CHECK(views.size() == (size_t)layout.views + 2);
            if (views.size() != (size_t)layout.views + 2)
                continue;
            for (int32_t v = 0; v < layout.views; v++) {
                const sl_view_desc& d = views[1 + v];
                const Tile& t = layout.tiles[v];
                CHECK(same_rect(d.viewport, t.vx, t.vy, t.vw, t.vh));
                CHECK(same_rect(d.scissor, t.sx, t.sy, t.sw, t.sh));
                CHECK(d.anchor == SL_ANCHOR_STRETCH);
                CHECK(!is_2d(d) && in_perspective(d));
            }
            const sl_view_desc& full = views.back();
            CHECK(same_rect(full.viewport, 0, 0, 640, 480) && full.anchor == SL_ANCHOR_STRETCH);
            const std::vector<uint64_t> got = ids_of(views);
            CHECK(distinct(got));
            if (frame == 0)
                ids = got;
            CHECK(got == ids);
        }
        // The clear's and the whole screen's ids are the same in every layout.
        if (!all.empty() && ids.size() >= 2) {
            CHECK(ids.front() == all.front());
            CHECK(ids.back() == all.back());
        }
        if (all.empty())
            all = ids;
    }
    preburst_view_counts counts{};
    preburst_view_get_counts(&counts);
    CHECK(counts.tiles == 2 * (2 + 3 + 4));

    // Split-tile 2D views carry their logical tile rect (2P, 3P, 4P), cleared back to zero on fullscreen.
    for (const auto& layout : layouts) {
        for (int32_t v = 0; v < layout.views; v++) {
            TCameraCtrl::set_split_viewport(layout.views, v);
            const Tile& t = layout.tiles[v];
            CHECK(same_rect(preburst_screen_state()->tile, t.sx, t.sy, t.sw, t.sh));
            draw_2d();
        }
        TCameraCtrl::set_fullscreen_viewport();
        CHECK(same_rect(preburst_screen_state()->tile, 0, 0, 0, 0));
        whole_screen();
        draw_2d();
        const std::vector<sl_view_desc> views = end_frame();
        CHECK(views.size() == (size_t)layout.views + 2);
        if (views.size() == (size_t)layout.views + 2) {
            for (int32_t v = 0; v < layout.views; v++) {
                const Tile& t = layout.tiles[v];
                CHECK(is_2d(views[1 + v]));
                CHECK(same_rect(views[1 + v].tile, t.sx, t.sy, t.sw, t.sh));
            }
            CHECK(is_2d(views.back()) && same_rect(views.back().tile, 0, 0, 0, 0));
        }
    }
    return finish("view_split_tiles");
}

// At 16:9 the full-width perspective scene is SL_ANCHOR_STRETCH, which widescreen widens to the display; a perspective
// view of part of the width, and an orthographic one of the whole, are SL_ANCHOR_CENTER. With widescreen off the
// main target keeps the game's 640 columns, where a stretched view shows as a centered one does: sonarlib's
// gpu_window and gpu_goldens show that on the GPU sink, which this null sink does not draw.
int preburst_check_view_hor_plus() {
    if (!start(16, 9))
        return 1;
    whole_screen();
    perspective();
    draw_3d();
    preburst_draw_viewport(0, 0, 320, 480, 0, 1);
    preburst_draw_scissor(0, 0, 320, 480);
    draw_3d();
    whole_screen();
    orthographic();
    draw_3d();
    const std::vector<sl_view_desc> views = end_frame();
    CHECK(views.size() == 4);
    if (views.size() == 4) {
        CHECK(in_perspective(views[1]) && views[1].anchor == SL_ANCHOR_STRETCH);
        CHECK(in_perspective(views[2]) && views[2].anchor == SL_ANCHOR_CENTER);
        CHECK(!in_perspective(views[3]) && views[3].anchor == SL_ANCHOR_CENTER);
    }
    return finish("view_hor_plus");
}

// No view without a draw: state set and changed with nothing drawn, the camera and a tile set and ended, make none;
// two draws in one state make one view, of the state they were drawn in; a frame of 2D alone has no scene's view.
int preburst_check_view_no_empty() {
    if (!start())
        return 1;
    // A set-up that draws nothing, as the radar's can.
    whole_screen();
    perspective();
    preburst_draw_viewport(0, 0, 320, 240, 0, 1);
    orthographic();
    look(1.0f);
    TCameraCtrl::set_split_viewport(2, 0);
    TCameraCtrl::set_fullscreen_viewport();
    std::vector<sl_view_desc> views = end_frame();
    CHECK(views.size() == 1);

    // Two draws in one state, then a state set and not drawn in.
    whole_screen();
    perspective();
    draw_3d();
    draw_3d();
    preburst_draw_viewport(0, 0, 320, 240, 0, 1);
    orthographic();
    views = end_frame();
    CHECK(views.size() == 2);
    if (views.size() == 2)
        CHECK(same_rect(views[1].viewport, 0, 0, 640, 480) && in_perspective(views[1]));

    // 2D alone.
    whole_screen();
    draw_2d();
    views = end_frame();
    CHECK(views.size() == 2);
    if (views.size() == 2)
        CHECK(is_2d(views[1]));

    preburst_view_counts counts{};
    preburst_view_get_counts(&counts);
    CHECK(counts.scenes == 1 && counts.refused == 0);
    return finish("view_no_empty");
}

// The game's shadow pass (begin_shadow_map_pass to end_shadow_map_pass) before the scene: a clear of the shadow map's
// square to the copy clear, the casters in the light's view in its 254-pixel scissor, both marked SL_VIEW_SHADOW_MAP
// and laid out against the frame's pixels, and then the scene in the camera's, unmarked. The pass's copy goes to the
// shadow map's copy target, which the texels' texture is from then on. The views keep their ids from frame to frame,
// and the pass's views are not counted as the scene's.
int preburst_check_view_shadow_map() {
    if (!start())
        return 1;
    static uint8_t texels[256 * 256]; // IA4: a byte a texel
    GC_Mtx light = {{1, 0, 0, 0}, {0, 0.5f, -0.8660254f, 0}, {0, 0.8660254f, 0.5f, -15000}};
    std::vector<uint64_t> first;
    for (int frame = 0; frame < 2; frame++) {
        whole_screen();
        look(5.0f);
        preburst_copy_clear_set(0, 0, 0, 0, 0xFFFFFF);
        preburst_draw_viewport(0, 0, 256, 256, 0, 1);
        preburst_draw_scissor(1, 1, 254, 254);
        perspective();
        preburst_view_shadow_begin(light);
        draw_3d();
        preburst_view_shadow_end(texels, 256, 256, GX_TF_IA4);
        whole_screen();
        perspective();
        draw_3d();
        const std::vector<sl_view_desc> views = end_frame();
        CHECK(views.size() == 4);
        if (views.size() != 4)
            continue;
        const uint32_t clears = SL_VIEW_CLEAR_COLOR | SL_VIEW_CLEAR_DEPTH;
        CHECK((views[1].flags & (SL_VIEW_SHADOW_MAP | clears)) == (SL_VIEW_SHADOW_MAP | clears));
        CHECK(same_rect(views[1].viewport, 0, 0, 256, 256) && same_rect(views[1].scissor, 0, 0, 256, 256));
        CHECK(views[1].clear_color.w == 0.0f && views[1].clear_depth == 1.0f);
        CHECK((views[2].flags & (SL_VIEW_SHADOW_MAP | clears)) == SL_VIEW_SHADOW_MAP);
        CHECK(views[2].anchor == SL_ANCHOR_CENTER);
        CHECK(same_rect(views[2].scissor, 1, 1, 254, 254));
        CHECK(std::memcmp(views[2].camera.view.m, light, sizeof light) == 0);
        CHECK((views[3].flags & SL_VIEW_SHADOW_MAP) == 0 && in_perspective(views[3]));
        CHECK(std::memcmp(views[3].camera.view.m, camera_matrix, sizeof camera_matrix) == 0);
        const std::vector<uint64_t> ids = ids_of(views);
        CHECK(distinct(ids));
        if (frame == 0)
            first = ids;
        CHECK(ids == first);
        const sl_texture target = preburst_texture_copy_target(texels, 256, 256, GX_TF_IA4);
        CHECK(target.id != 0);
        CHECK(preburst_texture_of(texels, 256, 256, GX_TF_IA4, 0, -1).id == target.id);
    }
    preburst_view_counts counts{};
    preburst_view_get_counts(&counts);
    CHECK(counts.scenes == 2 && counts.shadow_passes == 2 && counts.shadow_copies == 2 && counts.refused == 0);
    return finish("view_shadow_map");
}

// The snapshot's copy (copy_screen_to_texture): GXCopyTex of the 256 x 192 rectangle GXSetTexCopySrc sets at 64, 48,
// as RGB565, clearing what it copied. Core copies that rectangle of the scene's view drawn so far into the texels' copy
// target, at once as it clears, the clear the copy's (GXSetCopyClear's) colour, opaque, and depth; the 3D drawn after
// it goes in a view after the copied one.
int preburst_check_view_capture_rect() {
    if (!start())
        return 1;
    alignas(32) static uint8_t texels[256 * 192 * 2]; // RGB565: two bytes a texel
    whole_screen();
    look(5.0f);
    preburst_copy_clear_set(0x10, 0x20, 0x30, 0x40, 0x7FFFFF);
    perspective();
    draw_3d();
    preburst_view_capture(texels, 64, 48, 256, 192, GX_TF_RGB565, GX_TRUE);
    draw_3d();
    preburst_frame_end();
    sl_resolved_frame r{};
    CHECK(sl_render_present_resolved(1.0f, &r) == SL_OK);
    std::vector<sl_view_desc> scenes;
    for (uint32_t i = 0; i < r.view_count; i++)
        if (in_perspective(r.views[i]))
            scenes.push_back(r.views[i]);
    CHECK(scenes.size() == 2);
    CHECK(r.copy_count == 1);
    if (r.copy_count == 1) {
        const sl_copy_desc& c = r.copies[0];
        CHECK(same_rect(c.source, 64, 48, 256, 192));
        CHECK(c.format == SL_COPY_RGB565);
        CHECK(c.flags == (SL_COPY_FLAG_CLEAR_COLOR | SL_COPY_FLAG_CLEAR_DEPTH));
        CHECK(c.clear_color.x == 0x10 / 255.0f && c.clear_color.y == 0x20 / 255.0f && c.clear_color.z == 0x30 / 255.0f);
        CHECK(c.clear_color.w == 1.0f && c.clear_depth == (float)0x7FFFFF / 16777215.0f);
        CHECK(c.texture.id != 0 && c.texture.id == preburst_texture_copy_target(texels, 256, 192, GX_TF_RGB565).id);
    }
    preburst_view_counts counts{};
    preburst_view_get_counts(&counts);
    CHECK(counts.captures == 1 && counts.capture_copies == 1 && counts.refused == 0);
    return finish("view_capture_rect");
}

// Each pass of an object counts its draws apart (seam/objects.cpp, preburst_object_draw_id). The game's walks mark an
// object in its shadow pass as in its scene, and the pass draws it in some frames and not in others
// (TObjEnemy::render_shadows behind its actor's flag): here the object places a transform in the light's view, 15000
// up, in the frames the pass draws it, and one in the scene in each frame, 10 further along x a frame. Its scene
// transform keeps its id in every frame, never the pass's, and halfway between two frames lies halfway along its own
// way, not snapped, whether the pass drew the object in neither frame, either or both.
int preburst_check_view_pass_ids() {
    if (!start())
        return 1;
    static uint8_t texels[256 * 256]; // IA4: a byte a texel
    static char object;
    GC_Mtx light = {{1, 0, 0, 0}, {0, 0.5f, -0.8660254f, 0}, {0, 0.8660254f, 0.5f, -15000}};
    struct placed {
        uint64_t id;
        sl_xform xform;
    };
    // The object's draw at (x, y), as the game's walk marks it and a draw on the kits takes its view and id.
    const auto place = [](float x, float y) {
        preburst_object_begin(&object);
        placed p{};
        const sl_mat34* view = nullptr;
        if (preburst_view_draw(&view).id != 0) {
            const sl_mat34 world = {{{1, 0, 0, x}, {0, 1, 0, y}, {0, 0, 1, 0}}};
            p.id = preburst_object_draw_id(1);
            p.xform = sl_xform_set(preburst_frame_open(), p.id, &world, 0);
        }
        preburst_object_end();
        CHECK(p.id != 0 && p.xform.id != 0);
        return p;
    };
    const bool shadowed[] = {true, false, false, true, true, false};
    uint64_t scene_id = 0;
    for (int frame = 0; frame < 6; frame++) {
        whole_screen();
        look(5.0f);
        placed cast{};
        if (shadowed[frame]) {
            preburst_draw_viewport(0, 0, 256, 256, 0, 1);
            preburst_draw_scissor(1, 1, 254, 254);
            perspective();
            preburst_view_shadow_begin(light);
            cast = place(10.0f * (float)frame, 15000.0f);
            preburst_view_shadow_end(texels, 256, 256, GX_TF_IA4);
            whole_screen();
        }
        perspective();
        const placed seen = place(10.0f * (float)frame, 0.0f);
        if (frame == 0)
            scene_id = seen.id;
        CHECK(seen.id == scene_id);
        CHECK(!shadowed[frame] || cast.id != seen.id);
        preburst_frame_end();
        sl_resolved_frame r{};
        CHECK(sl_render_present_resolved(0.5f, &r) == SL_OK);
        const uint32_t n = sl_frame_number(seen.xform.id);
        CHECK(n != 0 && n <= r.xform_count);
        if (frame == 0 || n == 0 || n > r.xform_count)
            continue;
        const sl_mat34& m = r.xforms[n - 1];
        CHECK(r.snaps[n - 1] == SL_SNAP_NONE && r.xform_history[n - 1] == 1);
        CHECK(m.m[0][3] == 10.0f * (float)frame - 5.0f && m.m[1][3] == 0.0f);
    }
    return finish("view_pass_ids");
}

namespace {

// A list the game rebuilds each tick in an order of its own, as a particle kind's sprites (TQuadSprite): two quads of
// one texture's coordinates, drawn as the game's draw_textured_quad_at_depth draws them, at the places x gives.
class SpriteList : public TObject {
  public:
    explicit SpriteList(TObject* parent) : TObject(parent) {}
    float x[2] = {};
    void render() override {
        orthographic();
        set_constant_material_color(0xFFFFFFFFu);
        for (const float at : x) {
            f32 q[8] = {at, 100.0f, at + 16.0f, 116.0f, 0.0f, 0.0f, 1.0f, 1.0f};
            draw_textured_quad_at_depth(q, -1.0f);
        }
    }
};

} // namespace

// The particles' sprites with smooth motion on: a sprite list under tl_particle whose two quads trade places each
// frame, drawn by the game's particle pass (override/TMainTask_render_particle_effects.cpp, marked as the loads' frame
// marks it, override/run_frame.cpp), then the same list drawn again after the pass. The pass's run pairs with none,
// so each frame's sprites show where that frame drew them, never blended toward another sprite's place; the list drawn
// unmarked pairs by its signature with the last frame's, the blend the mark keeps the particles from.
int preburst_check_view_particles_unordered() {
    if (!start())
        return 1;
    CHECK(sl_render_set_smooth_motion(1) == SL_OK);
    CHECK(obj_heap == nullptr && alt_heap == nullptr); // the main task's destructor deletes them
    {
        TMainTask main;
        TObject particles(&main), models(&main);
        SpriteList sprites(&particles);
        TObject* const kept[2] = {tl_particle, tl_particlemodel};
        tl_particle = &particles;
        tl_particlemodel = &models;
        for (int frame = 0; frame < 3; frame++) {
            whole_screen();
            sprites.x[0] = frame % 2 == 0 ? 100.0f : 400.0f;
            sprites.x[1] = frame % 2 == 0 ? 400.0f : 104.0f;
            main.render_particle_effects();
            sprites.render();
            preburst_frame_end();
            sl_resolved_frame r{};
            CHECK(sl_render_present_resolved(0.5f, &r) == SL_OK);
            CHECK(r.frame_mesh_count == 2);
            if (frame == 0 || r.frame_mesh_count != 2)
                continue;
            CHECK(r.frame_mesh_snaps[0] == SL_SNAP_UNMATCHED && r.previous_frame_meshes[0].vertex_count == 0);
            CHECK(r.frame_mesh_snaps[1] == SL_SNAP_NONE && r.previous_frame_meshes[1].vertex_count != 0);
        }
        tl_particle = kept[0];
        tl_particlemodel = kept[1];
    }
    return finish("view_particles_unordered");
}

// The HUD windows' descriptors, which the game's units define and no header declares.
extern WindowDescriptor status_window_settings;
extern WindowDescriptor simple_status_window_layout;
extern WindowDescriptor twindow_action_palette_layout;
extern WindowDescriptor party_status_window_params;

// The HUD's anchors at 21:9, as the windows' rule (preburst_windows_render) marks a window alone, from the game's own
// layout: the player's status at layout point 0x1C (create_status_window) at its window's size alone and in split
// screen, the party's at 0xAB, all to the display's top left, and the action palette at 0x1F to its bottom right. A
// draw after the mark is cleared is centered. Each window's draws make a 2D view of its anchor, and the screen's counts
// take them by side. Then the 3D views: the radar's map, drawn in perspective inside its box at the top right
// (TRaderMapCore::render's override), is tied to the box, a view of the game's 2D at the box's anchor with its
// viewport and scissor as the game set them; the scene moved to the side of the in-game menu, a perspective view of
// the frame's size whose scissor holds it, stretches as the whole scene does while the menu's view rectangle is set
// (TWindowCtrlMain::set_left) in the play session, and the same view without it, as the character maker's preview,
// takes the default anchor, centered. A block of windows, the player's status and the item pack's menu under it as they
// rest in Forest 1, reaching past the frame's upper third, its middle in the middle row, keeps to the top left, where
// its first window rests, and so does a view drawn in it (preburst_draw_anchor_place). A scene's view is opened when
// the state its draws were drawn in changes, so the scissor set again closes the moved scene's before the rectangle is
// cleared.
int preburst_check_view_hud_anchors() {
    if (!start(21, 9))
        return 1;
    whole_screen();
    const auto window = [](int32_t layout, const WindowDescriptor& d) {
        const NJS_POINT2* at = get_window_layout_position(layout);
        const float position[2] = {at->x, at->y};
        preburst_draw_anchor_window(position, d.size);
        draw_2d();
        preburst_draw_anchor(0);
    };
    window(0x1C, status_window_settings);
    window(0x1F, twindow_action_palette_layout);
    window(0x1C, simple_status_window_layout);
    draw_2d();
    window(0xAB, party_status_window_params);
    draw_2d();
    const float radar_at[2] = {480.0f, 64.0f}, radar_size[2] = {128.0f, 128.0f};
    preburst_draw_anchor_window(radar_at, radar_size);
    perspective();
    preburst_draw_viewport(224.0f, -112.0f, 640.0f, 480.0f, 0.0f, 1.0f);
    preburst_draw_scissor(480, 64, 128, 128);
    draw_3d();
    preburst_draw_anchor(0);
    sl_panel_place block{};
    block.x = 28.0f;
    block.y = 37.0f;
    block.width = 338.0f;
    block.height = 250.0f;
    block.anchor = static_cast<uint32_t>(sl_anchor_of_rect(28.0f, 37.0f, 338.0f, 76.0f, 640, 480));
    preburst_draw_anchor_place(&block);
    draw_2d();
    perspective();
    preburst_draw_scissor(40, 120, 160, 120);
    draw_3d();
    preburst_draw_anchor(0);
    preburst_draw_viewport(80.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f);
    preburst_draw_scissor(80, 0, 640, 480);
    const main_phase_id phase = main_phase_state.cur;
    main_phase_state.cur = MAIN_PHASE_OFFLINE_GAME;
    TWindowCtrlMain::set_left(160.0f, 0);
    draw_3d();
    preburst_draw_scissor(80, 0, 640, 480);
    TWindowCtrlMain::set_left(0.0f, 0);
    draw_3d();
    preburst_draw_scissor(80, 0, 640, 480);
    main_phase_state.cur = phase;
    std::vector<int> anchors;
    std::vector<sl_view_desc> scenes;
    for (const sl_view_desc& v : end_frame()) {
        if (in_perspective(v))
            scenes.push_back(v);
        else if (is_2d(v))
            anchors.push_back((int)v.anchor);
    }
    const int left_top = SL_ANCHOR_LEFT | SL_ANCHOR_TOP, right_bottom = SL_ANCHOR_RIGHT | SL_ANCHOR_BOTTOM;
    const int center = SL_ANCHOR_CENTER;
    CHECK((anchors == std::vector<int>{left_top, right_bottom, left_top, center, left_top, center, left_top}));
    CHECK(scenes.size() == 4);
    if (scenes.size() == 4) {
        CHECK(is_2d(scenes[0]) && scenes[0].anchor == (SL_ANCHOR_RIGHT | SL_ANCHOR_TOP));
        CHECK(same_rect(scenes[0].viewport, 224.0f, -112.0f, 640.0f, 480.0f));
        CHECK(same_rect(scenes[0].scissor, 480, 64, 128, 128));
        CHECK(is_2d(scenes[1]) && scenes[1].anchor == left_top);
        CHECK(!is_2d(scenes[2]) && scenes[2].anchor == SL_ANCHOR_STRETCH);
        CHECK(!is_2d(scenes[3]) && scenes[3].anchor == SL_ANCHOR_CENTER);
    }
    preburst_screen_counts counts{};
    preburst_screen_get_counts(&counts);
    CHECK(counts.left == 4 && counts.right == 1 && counts.draws == 7);
    return finish("view_hud_anchors");
}

extern "C" void preburst_sdk_project_point(const float projection[4][4], int orthographic, const float vp[6],
                                           const float mtx[3][4], const float point[3], float out[3]);

namespace {

// The same float, bit for bit, or both NaN: a NaN's sign and payload are the host's, not the console's.
bool same_float(float a, float b) {
    uint32_t x = 0, y = 0;
    std::memcpy(&x, &a, sizeof x);
    std::memcpy(&y, &b, sizeof y);
    return x == y || (a != a && b != b);
}

} // namespace

// The draws' projection of a point (seam/screen.c, preburst_draw_project), which the game's project_world_to_screen
// takes in place of GXGetProjectionv, GXGetViewportv and GXProject, against the SDK's own GXTransform.c
// (tests/game_project_sdk.c) after GXSetProjection and GXSetViewport of the same values: the column and row the game
// keeps, bit for bit, over perspective and orthographic projections (centred, off centre, and with every element GX
// does not read set to junk, so that both read the same six), viewports at and off the frame's corner and with the
// depth range reversed, model-view matrices that move, turn and shear, and points before, beside and behind the eye,
// at it (a view depth of 0: GXProject's infinities and NaNs), far off and tiny.
int preburst_check_view_project_sdk() {
    if (!start())
        return 1;
    const float n = 1.0f, f = 21000.0f, y = 1.7320508f, x = y / (4.0f / 3.0f);
    const float j = 77.0f; // junk, in the elements GX never reads
    const float projections[6][4][4] = {
        {{x, 0, 0, 0}, {0, y, 0, 0}, {0, 0, -n / (f - n), -(f * n) / (f - n)}, {0, 0, -1, 0}},
        {{1.2f, 0, 0.3f, 0}, {0, 1.6f, -0.25f, 0}, {0, 0, -0.0001f, -1.0001f}, {0, 0, -1, 0}},
        {{x, j, 0.125f, j}, {j, y, -0.5f, j}, {j, j, -0.001f, -2.5f}, {j, j, j, j}},
        {{2.0f / 640.0f, 0, 0, -1}, {0, -2.0f / 480.0f, 0, 1}, {0, 0, -1, 0}, {0, 0, 0, 1}},
        {{0.01f, 0, 0, 0.3f}, {0, 0.02f, 0, -0.7f}, {0, 0, -0.0005f, -0.5f}, {0, 0, 0, 1}},
        {{0.003f, j, j, -0.25f}, {j, -0.004f, j, 0.5f}, {j, j, 0.002f, 1.5f}, {j, j, j, j}},
    };
    const int orthographic[6] = {0, 0, 0, 1, 1, 1};
    const float viewports[4][6] = {
        {0, 0, 640, 480, 0, 1},
        {80, -12.5f, 480, 360, 0.25f, 0.75f},
        {-3.5f, 7.25f, 640, 528, 1, 0},
        {0, 0, 1, 1, 0, 0},
    };
    const float matrices[3][3][4] = {
        {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, -50}},
        {{0.8f, 0, -0.6f, 10}, {0, 1, 0, -3}, {0.6f, 0, 0.8f, -200}},
        {{2, 0.5f, 0, 0.125f}, {0, 0.75f, 0.25f, 0}, {-0.25f, 0, 1.5f, 0}},
    };
    const float points[8][3] = {
        {0, 0, 0},
        {10, -20, -5},
        {0, 0, 50},
        {123.5f, -7.25f, 300},
        {-1e5f, 2e5f, -3e6f},
        {1e-30f, -1e-30f, 1e-30f},
        {3, 4, 49.999f},
        {-640, 480, -21000},
    };
    uint32_t compared = 0, at_eye = 0;
    for (int p = 0; p < 6; p++) {
        for (const auto& vp : viewports) {
            preburst_draw_projection(projections[p], orthographic[p]);
            preburst_draw_viewport(vp[0], vp[1], vp[2], vp[3], vp[4], vp[5]);
            for (const auto& m : matrices) {
                for (const auto& point : points) {
                    float sdk[3] = {}, seam[2] = {};
                    preburst_sdk_project_point(projections[p], orthographic[p], vp, m, point, sdk);
                    preburst_draw_project(m, point, seam);
                    CHECK(same_float(seam[0], sdk[0]) && same_float(seam[1], sdk[1]));
                    at_eye += sdk[0] != sdk[0] || sdk[1] != sdk[1];
                    compared++;
                }
            }
        }
    }
    CHECK(compared == 6u * 4u * 3u * 8u);
    CHECK(at_eye > 0); // the point at the eye's depth reached GXProject's NaNs
    // Before and behind the eye: what the seam says of the point, which GXProject does not.
    const float identity[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
    const float before[3] = {1, 2, -5}, behind[3] = {1, 2, 5};
    float out[2] = {};
    preburst_draw_projection(projections[0], 0);
    CHECK(preburst_draw_project(identity, before, out) == 1);
    CHECK(preburst_draw_project(identity, behind, out) == 0);
    preburst_draw_projection(projections[3], 1);
    CHECK(preburst_draw_project(identity, behind, out) == 1);
    return finish("view_project_sdk");
}

// The loading star's screen clamp (override/TLoadingCur_calc_clamp_offset.cpp): scales horizontally with the display's
// widening (preburst_draw_backdrop_columns) and uses full vertical bounds [12, 468] instead of the console's 4:3
// overscan inset [30, 610] x [50, 430].
int preburst_check_view_loading_star_bounds() {
    auto near_f = [](float a, float b) {
        const float d = a - b;
        return d > -0.05f && d < 0.05f;
    };
    auto check_case = [&](float widening, float expected_min_x, float expected_max_x) {
        CHECK(start());
        preburst_screen_set_widening(widening);
        alignas(TLoadingCur) unsigned char storage[sizeof(TLoadingCur)] = {};
        auto* cursor = reinterpret_cast<TLoadingCur*>(storage);
        NJS_POINT2 push = {0.0f, 0.0f};

        // Points just inside the widened left/right/top/bottom edges are not clamped.
        const float inside_tl[2] = {expected_min_x + 2.0f, 14.0f};
        CHECK(cursor->calc_clamp_offset(inside_tl, &push) == 0);
        CHECK(near_f(push.x, 0.0f) && near_f(push.y, 0.0f));

        const float inside_br[2] = {expected_max_x - 2.0f, 466.0f};
        CHECK(cursor->calc_clamp_offset(inside_br, &push) == 0);
        CHECK(near_f(push.x, 0.0f) && near_f(push.y, 0.0f));

        // Points past the left/bottom and right/top edges produce the exact pushback.
        const float past_lb[2] = {expected_min_x - 7.5f, 475.5f};
        CHECK(cursor->calc_clamp_offset(past_lb, &push) == 1);
        CHECK(near_f(push.x, 7.5f) && near_f(push.y, -7.5f));

        const float past_rt[2] = {expected_max_x + 9.0f, 2.0f};
        CHECK(cursor->calc_clamp_offset(past_rt, &push) == 1);
        CHECK(near_f(push.x, -9.0f) && near_f(push.y, 10.0f));

        preburst_screen_set_widening(0.0f);
        sl_shutdown();
    };

    // 4:3 (null sink widening = 1.0) -> columns [0, 640], inset 12 -> [12, 628]
    check_case(0.0f, 12.0f, 628.0f);
    // 16:9 -> widening 4/3, columns [-106.667, 746.667], inset 12 -> [-94.667, 734.667]
    check_case(4.0f / 3.0f, 320.0f - 320.0f * (4.0f / 3.0f) + 12.0f, 320.0f + 320.0f * (4.0f / 3.0f) - 12.0f);
    // 21:9 -> widening 7/4, columns [-240, 880], inset 12 -> [-228, 868]
    check_case(7.0f / 4.0f, -228.0f, 868.0f);

    if (failures == 0)
        std::printf("preburst_view_loading_star_bounds: passed\n");
    return failures != 0;
}
