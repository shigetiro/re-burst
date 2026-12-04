// The game's 3D strips (seam/strip.cpp, step 17i) on the null sink, through the game's own functions with the port's
// overrides: draw_particle_strip, draw_trail_strip, draw_line_list and draw_tri_fan_3d, each in the camera's space
// that load_camera_view_matrix loads, with the context's texture where the game binds it. Each frame ends as the game's
// copy ends it, and the present's resolved frame meshes and draws are read back. Each check runs in a process of its
// own, as the seams' state lives for the program: strip_families, strip_two_stages, strip_swap, strip_ids_stable and
// strip_hash (preburst_strip_*); strip_hash prints the last frame's hash, which tests/strip_hash_test.cmake compares
// over two runs.
#include "types.h"
#include "ginja/ParticleStrip.h"
#include "ginja/GinjaMaterialState.h"
#include "ginja/GinjaView.h"
#include "ginja/RenderSbssGlobals.h"
#include "pso/render/render_util.h"
#include "ginja/ScreenPrimitiveDraw.h"
#include "pso/render/ScreenSpriteDraw.h"
#include "pso/render/TriangleFan3D.h"
#include "pso/system/NinjaTypes.h"
#include "ginja/TrailStrip.h"
#include <dolphin/gx.h>
#include <dolphin/mtx.h>

#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/dev/render.h>
#include <sonar/kit/dolphin_os/dolphin_os.h>
#include <sonar/render.h>
#include <sonar/render/frame.h>
#include <sonar/sonar.h>

#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("game_strip.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

bool near(float a, float b) { return a - b < 1e-4f && b - a < 1e-4f; }

// A 640 x 480 frame on the null sink, its frames hashed.
bool start() {
    sl_init_desc init{};
    init.struct_size = sizeof init;
    init.app_name = "preburst_strip";
    init.log_level = SL_LOG_ERROR;
    init.flags = SL_INIT_NO_LOG_FILE;
    if (sl_init(&init) != SL_OK)
        return false;
    sl_render_desc desc{};
    desc.struct_size = sizeof desc;
    desc.sink = SL_RENDER_SINK_NULL;
    desc.width = 640;
    desc.height = 480;
    desc.flags = SL_RENDER_HASH_FRAMES;
    return sl_render_init(&desc) == SL_OK;
}

int finish(const char* name) {
    sl_shutdown();
    if (failures == 0)
        std::printf("preburst_%s: passed\n", name);
    return failures != 0;
}

// The draw context's texture, 4 x 4 RGBA8 texels, as load_context_texture_obj binds it.
alignas(32) uint8_t texels[64];
GinjaTextureHeader texture_header;
GinjaSceneState context;

// GX's perspective at 4:3 over the whole screen, the camera through the game's seam, which writes the look-at into
// *current_matrix, and the draw context's texture.
GC_Mtx camera_matrix;
void scene(float x = 3.0f) {
    const float n = 1.0f, f = 21000.0f, y = 1.7320508f, w = y / (4.0f / 3.0f);
    float m[4][4] = {{w, 0, 0, 0}, {0, y, 0, 0}, {0, 0, -n / (f - n), -(f * n) / (f - n)}, {0, 0, -1, 0}};
    preburst_draw_projection(m, 0);
    preburst_draw_viewport(0, 0, 640, 480, 0, 1);
    preburst_draw_scissor(0, 0, 640, 480);
    preburst_draw_scissor_offset(0, 0);
    current_matrix = &camera_matrix;
    const Vec eye = {x, 4.0f, 20.0f}, target = {0.0f, 0.0f, 0.0f}, up = {0.0f, 1.0f, 0.0f};
    set_camera_look_at(&eye, &target, &up);
    for (uint32_t i = 0; i < sizeof texels; i++)
        texels[i] = static_cast<uint8_t>(i * 37u + 11u);
    texture_header = GinjaTextureHeader{};
    texture_header.format = GX_TF_RGBA8;
    texture_header.width = 4;
    texture_header.height = 4;
    texture_header.size = sizeof texels;
    texture_header.pixels = reinterpret_cast<u32*>(texels);
    context = GinjaSceneState{};
    context.texture_header = &texture_header;
    current_render_context = &context;
}

// The frame ended as the game's copy ends it, as the present resolved it at alpha, halfway from the last frame's to
// it for 0.5; its pointers last to the next present.
sl_resolved_frame end_frame(float alpha = 1.0f) {
    preburst_frame_end();
    sl_resolved_frame r{};
    if (sl_render_present_resolved(alpha, &r) != SL_OK)
        CHECK(!"sl_render_present_resolved");
    return r;
}

// The draw of frame mesh `mesh` (its index), and its view.
const sl_draw_desc* draw_of_mesh(const sl_resolved_frame& r, uint32_t mesh, sl_view* view = nullptr) {
    for (uint32_t i = 0; i < r.draw_count; ++i)
        if (r.draws[i].desc.mesh.id == mesh + 1) {
            if (view != nullptr)
                *view = r.draws[i].view;
            return &r.draws[i].desc;
        }
    return nullptr;
}

const preburst_screen_vertex* mesh_vertices(const sl_resolved_frame& r, uint32_t mesh) {
    return static_cast<const preburst_screen_vertex*>(r.frame_meshes[mesh].vertices);
}

std::vector<uint64_t> frame_ids() {
    const uint64_t* ids = nullptr;
    const uint32_t count = preburst_strip_frame_ids(&ids);
    return std::vector<uint64_t>(ids, ids + count);
}

preburst_strip_counts counts() {
    preburst_strip_counts c{};
    preburst_strip_get_counts(&c);
    return c;
}

bool same_color(const preburst_screen_vertex& v, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return v.color[0] == r && v.color[1] == g && v.color[2] == b && v.color[3] == a;
}

// The game's vertices: a particle strip of 4 and a trail of 5, their colors ARGB; two lines' 4 points, and a fan of 4
// with its texture coordinates, their colors RGBA as draw_line_list and draw_tri_fan_3d take them.
ParticleStripVertex particle[4] = {{-1, 0, 0, 0, 0, 0x80FF0000u},
                                   {1, 0, 0, 1, 0, 0x8000FF00u},
                                   {-1, 2, 0, 0, 1, 0x800000FFu},
                                   {1, 2, 0, 1, 1, 0xFFFFFFFFu}};
TrailStripVertex trail[5] = {{0, 0, 1, 0x40FF8000u},
                             {0, 1, 1, 0x40FF8000u},
                             {1, 0, 1, 0x40FF8000u},
                             {1, 1, 1, 0x40FF8000u},
                             {2, 0, 1, 0x40FF8000u}};
Vec line_points[4] = {{0, 0, 0}, {2, 0, 0}, {2, 2, 0}, {0, 2, 0}};
u32 line_colors[4] = {0xFF102030u, 0xFF405060u, 0xFF708090u, 0xFFA0B0C0u};
Vec fan_points[4] = {{0, 0, -1}, {1, 0, -1}, {1, 1, -1}, {0, 1, -1}};
u32 fan_colors[4] = {0x11223344u, 0x55667788u, 0x99AABBCCu, 0xDDEEFF00u};
NJS_TEX fan_uvs[4] = {{0, 0}, {255, 0}, {255, 255}, {0, 255}};

NJS_POINT3COL lines() { return NJS_POINT3COL{line_points, line_colors, nullptr, 4}; }
NJS_POINT3COL fan() { return NJS_POINT3COL{fan_points, fan_colors, fan_uvs, 4}; }

// Every family once, and the lines at their widths: the particle strip textured and blended, the trail blended, the
// lines as a list and a strip 2 pixels wide (12 sixths) and a list at width 0, and the fan textured and blended.
void draw_families() {
    draw_particle_strip(particle, 4, 1);
    draw_trail_strip(trail, 5, 1);
    NJS_POINT3COL l = lines();
    draw_line_list(&l, 2, 4);
    draw_line_list(&l, 2, 4 | 0x10);
    set_line_width(0);
    draw_line_list(&l, 2, 0);
    NJS_POINT3COL f = fan();
    draw_tri_fan_3d(&f, 4, 8 | 4);
}

// Draws each trail by draw_trail_strip.
void draw_trails(std::initializer_list<TrailStripVertex*> list) {
    for (TrailStripVertex* v : list)
        draw_trail_strip(v, 5, 1);
}

} // namespace

// Each family's draw is one frame mesh of its vertices in the view's world, which load_camera_view_matrix's camera
// leaves where the game placed them: a strip's and a fan's as triangles, a line's of a width as two triangles a
// segment, and one at width 0 as core's lines; 24 bytes a vertex, position, color and texture coordinate; the color
// turned from ARGB where the game turns it and kept where it does not; each drawn as an effect in the scene's view,
// with the context's texture when textured; and no draw left undrawn.
int preburst_check_strip_families() {
    if (!start())
        return 1;
    scene();
    const uint64_t left_before = preburst_draws_left();
    draw_families();
    CHECK(preburst_draws_left() == left_before);
    const sl_resolved_frame r = end_frame();

    struct Want {
        uint32_t vertices;
        sl_primitive primitive;
        uint32_t textures;
    };
    const Want want[6] = {{6, SL_PRIMITIVE_TRIANGLES, 1},  {9, SL_PRIMITIVE_TRIANGLES, 0},
                          {12, SL_PRIMITIVE_TRIANGLES, 0}, {18, SL_PRIMITIVE_TRIANGLES, 0},
                          {4, SL_PRIMITIVE_LINES, 0},      {6, SL_PRIMITIVE_TRIANGLES, 1}};
    CHECK(r.frame_mesh_count == 6);
    if (r.frame_mesh_count == 6) {
        for (uint32_t i = 0; i < 6; i++) {
            const sl_mesh_desc& m = r.frame_meshes[i];
            CHECK(m.vertex_count == want[i].vertices);
            CHECK(m.primitive == want[i].primitive);
            CHECK(m.vertex_stride == sizeof(preburst_screen_vertex));
            CHECK(m.attribute_count == 3);
            sl_view view{};
            const sl_draw_desc* d = draw_of_mesh(r, i, &view);
            CHECK(d != nullptr);
            if (d == nullptr)
                continue;
            CHECK(d->cls == SL_DRAW_CLASS_EFFECT);
            CHECK(d->texture_count == want[i].textures);
            CHECK(view.id >= 1 && view.id <= r.view_count);
            if (view.id >= 1 && view.id <= r.view_count) {
                const sl_view_desc& v = r.views[view.id - 1];
                CHECK((v.flags & SL_VIEW_2D) == 0);
                CHECK(std::memcmp(v.camera.view.m, camera_matrix, sizeof camera_matrix) == 0);
            }
        }
        // The strip's triangles 0 1 2 and 2 1 3, where the game placed them, colors turned from ARGB.
        const preburst_screen_vertex* p = mesh_vertices(r, 0);
        const int order[6] = {0, 1, 2, 2, 1, 3};
        for (int i = 0; i < 6; i++) {
            const ParticleStripVertex& g = particle[order[i]];
            CHECK(near(p[i].position[0], g.x) && near(p[i].position[1], g.y) && near(p[i].position[2], g.z));
            CHECK(p[i].uv[0] == g.u && p[i].uv[1] == g.v);
        }
        CHECK(same_color(p[0], 0xFF, 0x00, 0x00, 0x80));
        CHECK(same_color(p[1], 0x00, 0xFF, 0x00, 0x80));
        const preburst_screen_vertex* t = mesh_vertices(r, 1);
        CHECK(near(t[0].position[0], 0) && near(t[0].position[1], 0) && near(t[0].position[2], 1));
        CHECK(same_color(t[0], 0xFF, 0x80, 0x00, 0x40));
        CHECK(t[0].uv[0] == 0.0f && t[0].uv[1] == 0.0f);
        // The lines at width 0: the list's two segments, its points' colors turned as the game turns them.
        const preburst_screen_vertex* l = mesh_vertices(r, 4);
        CHECK(near(l[1].position[0], 2) && near(l[2].position[0], 2) && near(l[2].position[1], 2));
        CHECK(same_color(l[0], 0x10, 0x20, 0x30, 0xFF));
        CHECK(same_color(l[3], 0xA0, 0xB0, 0xC0, 0xFF));
        // The fan's triangles 0 1 2 and 0 2 3, colors as written, coordinates over 255.
        const preburst_screen_vertex* f = mesh_vertices(r, 5);
        CHECK(near(f[1].position[0], 1) && near(f[1].position[2], -1));
        CHECK(same_color(f[0], 0x11, 0x22, 0x33, 0x44));
        CHECK(f[1].uv[0] == 1.0f && f[1].uv[1] == 0.0f);
        CHECK(f[5].uv[0] == 0.0f && f[5].uv[1] == 1.0f);
    }
    const preburst_strip_counts c = counts();
    CHECK(c.particle == 1 && c.trail == 1 && c.line == 3 && c.fan == 1);
    CHECK(c.tev == 0 && c.dropped == 0 && c.refused == 0 && c.untextured == 0);
    return finish("strip_families");
}

// The telepipe's marker as TTelepipeMarker::render draws it (step 17j), its TEV through the seams its overrides call:
// the scene captured (capture_viewport_texture), two stages, the second the capture's texels at map 1 through texture
// matrix 0's projection over the first (setup_particle_tev), its coordinates offset by an indirect lookup of map 5
// (setup_indirect_tev_ordinary). The strip is one frame mesh drawn with the three maps' textures and the combiner's
// values, in a view after the captured one, the capture copied once, at the draw that reads it, and none left; the
// indirect lookup ended, the next strip, whose setup sets one stage, draws with the one texture.
alignas(32) uint8_t capture_texels[640 * 480 * 2];
alignas(32) uint8_t indirect_texels[64 * 64];

int preburst_check_strip_two_stages() {
    if (!start())
        return 1;
    scene();
    const uint64_t left_before = preburst_draws_left();
    preburst_view_counts v0{};
    preburst_view_get_counts(&v0);
    preburst_view_capture(capture_texels, 0, 0, 640, 480, GX_TF_RGB565, 0);
    float projected[3][4] = {{0.5f, 0, 0, 0.5f}, {0, -0.5f, 0, 0.5f}, {0, 0, 0, 1}};
    preburst_draw_texture_matrix(GX_TEXMTX0, projected, GX_MTX3x4);
    setup_particle_draw(1);
    preburst_draw_tev_counts(2, 2);
    preburst_draw_indirect_stages(1);
    preburst_draw_indirect(GX_INDTEXSTAGE0, GX_TEXCOORD0, GX_TEXMAP5, GX_ITS_1, GX_ITS_1);
    preburst_draw_tev_indirect(GX_TEVSTAGE1, GX_INDTEXSTAGE0, GX_ITF_8, GX_ITB_NONE, GX_ITM_0, GX_ITW_OFF, GX_ITW_OFF,
                               GX_FALSE, GX_FALSE, GX_ITBA_OFF);
    const float half[2][3] = {{0.5f, 0, 0}, {0, 0.5f, 0}};
    preburst_draw_indirect_matrix(GX_ITM_0, half, -2);
    preburst_draw_texture(GX_TEXMAP5, indirect_texels, 64, 64, GX_TF_I8, GX_REPEAT, GX_REPEAT, 0, -1);
    preburst_draw_tev_stage(GX_TEVSTAGE1, GX_TEXCOORD1, GX_TEXMAP1, GX_COLOR0A0, GX_DECAL);
    preburst_draw_texgen(GX_TEXCOORD1, GX_TG_MTX3x4, GX_TG_POS, GX_TEXMTX0);
    preburst_draw_texture(GX_TEXMAP1, capture_texels, 640, 480, GX_TF_RGB565, GX_CLAMP, GX_CLAMP, 0, -1);
    emit_particle_strip_vertices(particle, 4);
    end_particle_draw();
    preburst_draw_tev_direct(GX_TEVSTAGE1);
    preburst_draw_indirect_stages(0);
    draw_particle_strip(particle, 4, 1);
    CHECK(preburst_draws_left() == left_before);
    const sl_resolved_frame r = end_frame();
    CHECK(r.frame_mesh_count == 2);
    if (r.frame_mesh_count == 2) {
        sl_view first{}, second{};
        const sl_draw_desc* d = draw_of_mesh(r, 0, &first);
        CHECK(d != nullptr && d->texture_count == 3 && d->combiner_params != nullptr);
        const sl_draw_desc* e = draw_of_mesh(r, 1, &second);
        CHECK(e != nullptr && e->texture_count == 1 && e->combiner_params == nullptr);
        CHECK(first.id != 0 && first.id == second.id);
    }
    preburst_view_counts v{};
    preburst_view_get_counts(&v);
    CHECK(v.captures == v0.captures + 1 && v.capture_copies == v0.capture_copies + 1);
    const preburst_strip_counts c = counts();
    CHECK(c.tev == 1 && c.particle == 2 && c.dropped == 0 && c.refused == 0);
    return finish("strip_two_stages");
}

// GX's swaps through the game's own functions (render_util_head.cpp's, the port's overrides), as
// begin_window_sweep_draw and the Gol Dragon's flash set them: set_tev_swap_channels(3, 3, 3, 3) reads alpha in every
// channel of stage 0's color and sample, set_tev_swap_mode(0) GXInit's red table, and init_tev_swap and
// set_tev_swap_mode(3) read each channel as itself again. A strip drawn swapped takes a material of its own, the
// strips drawn unswapped before and after it one material; none is left undrawn.
int preburst_check_strip_swap() {
    if (!start())
        return 1;
    scene();
    const uint8_t alpha[4] = {3, 3, 3, 3}, red[4] = {0, 0, 0, 3};
    const sl_ninja_screen_state* s = preburst_screen_state();
    CHECK(s->swapped == 0);
    const uint64_t left_before = preburst_draws_left();
    draw_particle_strip(particle, 4, 1);
    set_tev_swap_channels(3, 3, 3, 3);
    CHECK(s->swapped == 1);
    CHECK(std::memcmp(s->ras_swap, alpha, 4) == 0 && std::memcmp(s->texture_swap, alpha, 4) == 0);
    draw_particle_strip(particle, 4, 1);
    init_tev_swap();
    CHECK(s->swapped == 0);
    draw_particle_strip(particle, 4, 1);
    CHECK(preburst_draws_left() == left_before);
    set_tev_swap_mode(0);
    CHECK(s->swapped == 1);
    CHECK(std::memcmp(s->ras_swap, red, 4) == 0 && std::memcmp(s->texture_swap, red, 4) == 0);
    set_tev_swap_mode(3);
    CHECK(s->swapped == 0);
    set_tev_swap_mode(4); // past the game's table: ignored, as the original ignores it
    CHECK(s->swapped == 0);
    const sl_resolved_frame r = end_frame();
    CHECK(r.frame_mesh_count == 3);
    if (r.frame_mesh_count == 3) {
        const sl_draw_desc* d[3] = {draw_of_mesh(r, 0), draw_of_mesh(r, 1), draw_of_mesh(r, 2)};
        CHECK(d[0] != nullptr && d[1] != nullptr && d[2] != nullptr);
        if (d[0] != nullptr && d[1] != nullptr && d[2] != nullptr) {
            CHECK(d[0]->material.id == d[2]->material.id);
            CHECK(d[1]->material.id != d[0]->material.id);
        }
    }
    return finish("strip_swap");
}

// The ids: one a draw, by the game's object that draws it, family and vertices, with a count of the same draws in the
// frame. Two trails in the console's memory, one drawn twice, and one on the host's stack, each draw's id distinct; the
// same draws next frame keep their ids and blend from the last frame's meshes; drawn in another order, each keeps its
// vertices' id; the same vertices drawn by two of the game's objects (seam/objects.cpp) take an id each, which each
// keeps when the objects draw in the other order.
int preburst_check_strip_ids_stable() {
    if (sl_dolphin_os_memory_create(0x100000u, nullptr) != SL_OK) {
        CHECK(!"sl_dolphin_os_memory_create");
        return finish("strip_ids_stable");
    }
    if (!start())
        return 1;
    uint8_t* base = static_cast<uint8_t*>(sl_dolphin_os_memory_base());
    TrailStripVertex* a = reinterpret_cast<TrailStripVertex*>(base + 0x10000);
    TrailStripVertex* b = reinterpret_cast<TrailStripVertex*>(base + 0x10100);
    std::memcpy(a, trail, sizeof trail);
    std::memcpy(b, trail, sizeof trail);
    TrailStripVertex on_stack[5];
    std::memcpy(on_stack, trail, sizeof trail);
    CHECK(preburst_heap_owns(a) && preburst_heap_owns(b) && !preburst_heap_owns(on_stack));

    scene();
    draw_trails({a, b, a, on_stack});
    end_frame();
    const std::vector<uint64_t> first = frame_ids();
    CHECK(first.size() == 4);
    for (size_t i = 0; i < first.size(); i++)
        for (size_t j = i + 1; j < first.size(); j++)
            CHECK(first[i] != first[j]);

    scene();
    draw_trails({a, b, a, on_stack});
    sl_resolved_frame r = end_frame(0.5f);
    CHECK(frame_ids() == first);
    CHECK(r.frame_mesh_count == 4);
    for (uint32_t i = 0; i < r.frame_mesh_count; i++)
        CHECK(r.previous_frame_meshes[i].vertex_count == r.frame_meshes[i].vertex_count &&
              r.frame_mesh_snaps[i] == SL_SNAP_NONE);

    // b first: a's first and second draws keep theirs.
    scene();
    draw_trails({b, a, a});
    end_frame();
    const std::vector<uint64_t> moved = frame_ids();
    CHECK(moved.size() == 3);
    if (first.size() == 4 && moved.size() == 3) {
        CHECK(moved[0] == first[1]);
        CHECK(moved[1] == first[0]);
        CHECK(moved[2] == first[2]);
    }

    // a's vertices drawn by two objects, each with an id of its own and none of the draws outside them; the objects
    // drawn in the other order, each keeps its id.
    const void* one = base + 0x20000;
    const void* two = base + 0x20100;
    scene();
    preburst_object_begin(one);
    draw_trails({a});
    preburst_object_end();
    preburst_object_begin(two);
    draw_trails({a});
    preburst_object_end();
    end_frame();
    const std::vector<uint64_t> owned = frame_ids();
    scene();
    preburst_object_begin(two);
    draw_trails({a});
    preburst_object_end();
    preburst_object_begin(one);
    draw_trails({a});
    preburst_object_end();
    r = end_frame(0.5f);
    const std::vector<uint64_t> swapped = frame_ids();
    CHECK(owned.size() == 2 && swapped.size() == 2);
    if (first.size() == 4 && owned.size() == 2 && swapped.size() == 2) {
        CHECK(owned[0] != owned[1]);
        CHECK(owned[0] != first[0] && owned[1] != first[0]);
        CHECK(swapped[0] == owned[1]);
        CHECK(swapped[1] == owned[0]);
    }
    CHECK(r.frame_mesh_count == 2);
    for (uint32_t i = 0; i < r.frame_mesh_count; i++)
        CHECK(r.frame_mesh_snaps[i] == SL_SNAP_NONE);
    const preburst_strip_counts c = counts();
    CHECK(c.trail == 15 && c.dropped == 0 && c.refused == 0);
    const int result = finish("strip_ids_stable");
    sl_dolphin_os_memory_destroy();
    return result;
}

// Three frames of every family, the camera and the strips moved each frame, the strips' vertices in the console's
// memory: prints the last frame's hash, the same on every run (tests/strip_hash_test.cmake runs it twice).
int preburst_check_strip_hash() {
    if (sl_dolphin_os_memory_create(0x100000u, nullptr) != SL_OK) {
        CHECK(!"sl_dolphin_os_memory_create");
        return finish("strip_hash");
    }
    if (!start())
        return 1;
    uint8_t* base = static_cast<uint8_t*>(sl_dolphin_os_memory_base());
    ParticleStripVertex* p = reinterpret_cast<ParticleStripVertex*>(base + 0x20000);
    TrailStripVertex* t = reinterpret_cast<TrailStripVertex*>(base + 0x20100);
    uint64_t hash = 0;
    for (int frame = 0; frame < 3; frame++) {
        scene(3.0f + static_cast<float>(frame));
        std::memcpy(p, particle, sizeof particle);
        std::memcpy(t, trail, sizeof trail);
        for (int i = 0; i < 4; i++)
            p[i].y += 0.25f * static_cast<float>(frame);
        for (int i = 0; i < 5; i++)
            t[i].x -= 0.5f * static_cast<float>(frame);
        draw_particle_strip(p, 4, 1);
        draw_trail_strip(t, 5, 0);
        NJS_POINT3COL l = lines();
        draw_line_list(&l, 2, 0x10);
        NJS_POINT3COL f = fan();
        draw_tri_fan_3d(&f, 4, 8);
        end_frame();
        hash = sl_render_frame_hash();
    }
    CHECK(hash != 0);
    std::printf("preburst_strip_hash: %016" PRIx64 "\n", hash);
    const preburst_strip_counts c = counts();
    CHECK(c.particle == 3 && c.trail == 3 && c.line == 3 && c.fan == 3 && c.dropped == 0);
    const int result = finish("strip_hash");
    sl_dolphin_os_memory_destroy();
    return result;
}
