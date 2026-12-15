// SPDX-License-Identifier: GPL-3.0-or-later
// The game's screen draws on sonarlib's Ninja kit (kits/ninja/screen.h): the 2D the game draws straight to GX, its
// sprites, fades, windows, text and lines. The overrides of the game's draws keep the game's arithmetic and hand the
// vertices they wrote to GX here (preburst_screen_begin and preburst_screen_end), and the overrides of its GX state
// calls hand the state (preburst_draw_*). The game's 3D strips (seam/strip.cpp, step 17i) draw in the same state
// through preburst_screen_draw_world, with the TEV the game sets past the state's one stage for them, its further
// stages, generators and indirect stages (step 17j): the telepipe's and the refraction's. This is the only file that
// calls the kit.
//
// The kit's object and the textures' cache live until the program ends, by _Exit, with the render module, which never
// stops before it.
#include "preburst_seam.h"
#include "preburst_seam_internal.h"

#include <sonar/fmt/gx/material.h>
#include <sonar/fmt/gx/projection.h>
#include <sonar/kit/ninja/screen.h>
#include <sonar/log.h>
#include <sonar/render.h>
#include <sonar/sonar.h>

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

// The game writes the kit's vertices.
_Static_assert(sizeof(preburst_screen_vertex) == sizeof(sl_ninja_screen_vertex), "a vertex is the kit's");
_Static_assert(offsetof(preburst_screen_vertex, color) == offsetof(sl_ninja_screen_vertex, color),
               "a vertex is the kit's");
_Static_assert(offsetof(preburst_screen_vertex, uv) == offsetof(sl_ninja_screen_vertex, uv), "a vertex is the kit's");

// The game's EFB, 640 x 480 in each render mode it sets.
enum { frame_width = 640, frame_height = 480 };

// The draws' state, GXInit's until the game sets it (preburst_seam.h).
static sl_ninja_screen_state state = {
    SL_SIZE(sl_ninja_screen_state),
    .position = {{{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}}},
    .projection =
        {{{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}}},
    .viewport = {0.0f, 0.0f, (float)frame_width, (float)frame_height, 0.0f, 1.0f},
    .scissor = {0, 0, frame_width, frame_height},
    .orthographic = 1,
    .blend_mode = SL_GX_BM_NONE,
    .blend_source = SL_GX_BL_SRCALPHA,
    .blend_destination = SL_GX_BL_INVSRCALPHA,
    .logic_op = SL_GX_LO_CLEAR,
    .depth_test = 1,
    .depth_compare = SL_GX_LEQUAL,
    .depth_write = 1,
    .early_depth = 1,
    .cull = SL_GX_CULL_BACK,
    .alpha_compare = {SL_GX_ALWAYS, SL_GX_ALWAYS},
    .alpha_op = SL_GX_AOP_AND,
};
static int32_t textured;

static sl_ninja_screen* screen;
static sl_ninja_screen_vertex* vertices; // the open draw's, and room for the largest yet
static uint32_t capacity;
static uint32_t open_count; // the open draw's vertices; 0 with none open
static sl_ninja_screen_primitive open_primitive;
static uint64_t dropped, untextured, text, left, right, edges, over, in_scene, backdrops;
static uint64_t tev_draws; // the world's draws recorded with a tev (preburst_screen_tev_draws)
static uint64_t drawn;     // the 2D draws the kit took (preburst_screen_drawn)

// The overrides mark their draws with preburst_seam.h's values, which are sonarlib's.
_Static_assert(PREBURST_ANCHOR_LEFT == SL_ANCHOR_LEFT, "the anchors are sonarlib's");
_Static_assert(PREBURST_ANCHOR_RIGHT == SL_ANCHOR_RIGHT, "the anchors are sonarlib's");
_Static_assert(PREBURST_ANCHOR_STRETCH == SL_ANCHOR_STRETCH, "the anchors are sonarlib's");
_Static_assert(PREBURST_ANCHOR_BOTTOM == SL_ANCHOR_BOTTOM, "the anchors are sonarlib's");
_Static_assert(PREBURST_KIND_OVER_SCENE == SL_NINJA_SCREEN_OVER_SCENE, "the kinds are the kit's");
_Static_assert(PREBURST_KIND_EDGES == SL_NINJA_SCREEN_EDGES, "the kinds are the kit's");
_Static_assert(PREBURST_KIND_BACKDROP == SL_NINJA_SCREEN_BACKDROP, "the kinds are the kit's");
_Static_assert(PREBURST_KIND_BACKDROP_REPEATED == SL_NINJA_SCREEN_BACKDROP_REPEATED, "the kinds are the kit's");
_Static_assert(PREBURST_KIND_BACKDROP_MIRRORED == SL_NINJA_SCREEN_BACKDROP_MIRRORED, "the kinds are the kit's");
_Static_assert(PREBURST_KIND_BACKDROP_HELD == SL_NINJA_SCREEN_BACKDROP_HELD, "the kinds are the kit's");
_Static_assert(PREBURST_KIND_BACKDROP_FEATHERED == SL_NINJA_SCREEN_BACKDROP_FEATHERED, "the kinds are the kit's");
_Static_assert(PREBURST_KIND_BACKDROP_BLENDED == SL_NINJA_SCREEN_BACKDROP_BLENDED, "the kinds are the kit's");

// --- The draws' state ---------------------------------------------------------------------------------------------

void preburst_draw_blend(int32_t mode, int32_t source, int32_t destination, int32_t logic_op) {
    state.blend_mode = (uint8_t)mode;
    state.blend_source = (uint8_t)source;
    state.blend_destination = (uint8_t)destination;
    state.logic_op = (uint8_t)logic_op;
}

void preburst_draw_depth(int32_t test, int32_t compare, int32_t write) {
    state.depth_test = test != 0;
    state.depth_compare = (uint8_t)compare;
    state.depth_write = write != 0;
}

void preburst_draw_early_depth(int32_t early) { state.early_depth = early != 0; }

void preburst_draw_alpha_compare(int32_t compare0, int32_t reference0, int32_t op, int32_t compare1,
                                 int32_t reference1) {
    state.alpha_compare[0] = (uint8_t)compare0;
    state.alpha_reference[0] = (uint8_t)reference0;
    state.alpha_op = (uint8_t)op;
    state.alpha_compare[1] = (uint8_t)compare1;
    state.alpha_reference[1] = (uint8_t)reference1;
}

void preburst_draw_cull(int32_t mode) { state.cull = (uint8_t)mode; }

// The scene's view holds the viewport, scissor, scissor offset and projection too: it syncs before each changes.

void preburst_draw_viewport(float left, float top, float width, float height, float near_z, float far_z) {
    preburst_view_sync();
    state.viewport = (sl_viewport){left, top, width, height, near_z, far_z};
}

void preburst_draw_scissor(uint32_t left, uint32_t top, uint32_t width, uint32_t height) {
    preburst_view_sync();
    state.scissor = (sl_rect){(int32_t)left, (int32_t)top, width, height};
}

void preburst_draw_scissor_offset(int32_t x, int32_t y) {
    preburst_view_sync();
    state.scissor_offset_x = x;
    state.scissor_offset_y = y;
}

void preburst_draw_position_matrix(const float matrix[3][4]) {
    memcpy(state.position.m, matrix, sizeof state.position.m);
}

void preburst_draw_projection(const float matrix[4][4], int32_t orthographic) {
    preburst_view_sync();
    memcpy(state.projection.m, matrix, sizeof state.projection.m);
    state.orthographic = orthographic != 0;
}

int32_t preburst_draw_held_projection(float out[4][4]) {
    memcpy(out, state.projection.m, sizeof state.projection.m);
    return !state.orthographic;
}

int32_t preburst_draw_project(const float matrix[3][4], const float point[3], float out[2]) {
    const sl_viewport* v = &state.viewport;
    const float viewport[6] = {v->x, v->y, v->width, v->height, v->min_depth, v->max_depth};
    float at[3] = {0.0f, 0.0f, 0.0f};
    const int in_front =
        sl_gx_project(point, matrix, (const float (*)[4])state.projection.m, state.orthographic, viewport, at);
    out[0] = at[0];
    out[1] = at[1];
    return in_front;
}

// --- GX's TEV past the state's one stage (step 17j) ---------------------------------------------------------------

// The TEV the game set (preburst_tev), for its 3D strips past the state's one stage and for the Ginja draws: GXInit's
// counts, one stage, one generator and no indirect stage, until the game sets them. Stage 0 is the state's from each
// one-stage setup on (preburst_draw_textured), which sets stage 0's order and op.
static preburst_tev tev = {.stage_count = 1, .texgen_count = 1};

const preburst_tev* preburst_draw_tev(void) { return &tev; }

// The game's one-stage setups (set_tev_stage_mode(1), set_tev_passclr) set one TEV stage on the console.
void preburst_draw_textured(int32_t on) {
    textured = on != 0;
    state.tev_mode = on ? SL_NINJA_TEV_MODULATE : SL_NINJA_TEV_PASSCLR;
    if (tev.stage_count != 1 || (tev.stages_set & 1u) != 0)
        tev.generation++;
    tev.stage_count = 1;
    tev.stages_set &= ~1u;
}

void preburst_draw_tev_counts(int32_t stages, int32_t texgens) {
    if (stages >= 1 && stages <= 16)
        tev.stage_count = (uint8_t)stages;
    if (texgens >= 0 && texgens <= 8)
        tev.texgen_count = (uint8_t)texgens;
    tev.generation++;
}

void preburst_draw_tev_stage(int32_t stage, int32_t texcoord, int32_t map, int32_t channel, int32_t mode) {
    if (stage < 0 || stage >= 16 || mode < SL_NINJA_TEV_MODULATE || mode > SL_NINJA_TEV_PASSCLR)
        return;
    if (stage == 0) { // the state's one stage: map 0's texture, or none, in the mode
        textured = map == 0 && mode != SL_NINJA_TEV_PASSCLR;
        state.tev_mode = (uint32_t)mode;
        return;
    }
    tev.stages[stage] = (sl_ninja_ginja_stage){
        .stage = (uint8_t)stage,
        .texcoord = (uint8_t)(texcoord >= 0 && texcoord < 8 ? texcoord : 0xFF),
        .texture_map = (uint8_t)(map >= 0 && map < PREBURST_TEXTURE_MAPS ? map : 0xFF),
        .channel = (uint8_t)(channel >= 0 && channel <= 8 ? channel : 0xFF),
        .mode = (uint8_t)mode,
    };
    tev.stages_set |= 1u << stage;
    tev.generation++;
}

void preburst_draw_texgen(int32_t texcoord, int32_t function, int32_t source, int32_t matrix) {
    if (texcoord < 0 || texcoord >= 8 || function < 0 || function > 10 || source < 0 || source > 20 || matrix < 30 ||
        matrix > 60 || matrix % 3 != 0)
        return;
    tev.texgens[texcoord] =
        (sl_ninja_ginja_texgen){(uint8_t)texcoord, (uint8_t)function, (uint8_t)source, (uint8_t)matrix};
    tev.texgens_set |= 1u << texcoord;
    tev.generation++;
}

void preburst_draw_texgen_count(int32_t texgens) {
    if (texgens < 0 || texgens > 8 || tev.texgen_count == (uint8_t)texgens)
        return;
    tev.texgen_count = (uint8_t)texgens;
    tev.generation++;
}

void preburst_draw_indirect_stages(int32_t count) {
    if (count >= 0 && count <= 4 && tev.indirect_count != (uint8_t)count) {
        tev.indirect_count = (uint8_t)count;
        tev.generation++;
    }
}

void preburst_draw_indirect(int32_t ind_stage, int32_t texcoord, int32_t map, int32_t scale_s, int32_t scale_t) {
    if (ind_stage < 0 || ind_stage >= 4 || texcoord < 0 || texcoord >= 8 || map < 0 || map >= PREBURST_TEXTURE_MAPS ||
        scale_s < 0 || scale_s > 8 || scale_t < 0 || scale_t > 8)
        return;
    tev.indirects[ind_stage] = (sl_ninja_indirect_stage){.texcoord = (uint8_t)texcoord,
                                                         .texture_map = (uint8_t)map,
                                                         .scale_s = (uint8_t)scale_s,
                                                         .scale_t = (uint8_t)scale_t};
    tev.generation++;
}

void preburst_draw_tev_indirect(int32_t stage, int32_t ind_stage, int32_t format, int32_t bias, int32_t matrix,
                                int32_t wrap_s, int32_t wrap_t, int32_t add_prev, int32_t utc_lod, int32_t alpha) {
    if (stage < 0 || stage >= 16 || ind_stage < 0 || ind_stage >= 4 || format < 0 || format > 3 || bias < 0 ||
        bias > 7 || matrix < 0 || matrix > 11 || matrix == 4 || matrix == 8 || wrap_s < 0 || wrap_s > 6 || wrap_t < 0 ||
        wrap_t > 6 || alpha < 0 || alpha > 3)
        return;
    tev.uses[stage] = (sl_ninja_tev_indirect){.stage = (uint8_t)stage,
                                              .ind_stage = (uint8_t)ind_stage,
                                              .format = (uint8_t)format,
                                              .bias = (uint8_t)bias,
                                              .matrix = (uint8_t)matrix,
                                              .wrap_s = (uint8_t)wrap_s,
                                              .wrap_t = (uint8_t)wrap_t,
                                              .add_prev = (uint8_t)(add_prev != 0),
                                              .utc_lod = (uint8_t)(utc_lod != 0),
                                              .bump_alpha = (uint8_t)alpha};
    // GXSetTevDirect's use, all zero, is no use.
    if (ind_stage == 0 && format == 0 && bias == 0 && matrix == 0 && wrap_s == 0 && wrap_t == 0 && add_prev == 0 &&
        utc_lod == 0 && alpha == 0)
        tev.uses_set &= ~(1u << stage);
    else
        tev.uses_set |= 1u << stage;
    tev.generation++;
}

void preburst_draw_tev_direct(int32_t stage) { preburst_draw_tev_indirect(stage, 0, 0, 0, 0, 0, 0, 0, 0, 0); }

void preburst_draw_indirect_matrix(int32_t matrix, const float m[2][3], int32_t exp) {
    if (matrix < 1 || matrix > 3 || exp < -17 || exp > 14)
        return;
    memcpy(tev.matrices[matrix - 1], m, sizeof tev.matrices[0]);
    tev.exps[matrix - 1] = (int8_t)exp;
    tev.generation++;
}

// The texture matrices 0 to 9 the game loaded (preburst_draw_texture_matrix), each the identity until loaded, and the
// loads of other ids.
#define PREBURST_IDENTITY {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}
static float texture_matrices[10][3][4] = {PREBURST_IDENTITY, PREBURST_IDENTITY, PREBURST_IDENTITY, PREBURST_IDENTITY,
                                           PREBURST_IDENTITY, PREBURST_IDENTITY, PREBURST_IDENTITY, PREBURST_IDENTITY,
                                           PREBURST_IDENTITY, PREBURST_IDENTITY};
#undef PREBURST_IDENTITY
static uint64_t texture_matrices_ignored;

void preburst_draw_texture_matrix(int32_t id, const float (*matrix)[4], int32_t type) {
    if (id < 30 || id > 57 || (id - 30) % 3 != 0) { // GX_TEXMTX0 to GX_TEXMTX9, 30 + 3k
        texture_matrices_ignored++;
        return;
    }
    float (*kept)[4] = texture_matrices[(id - 30) / 3];
    const int rows = type == 1 ? 2 : 3; // GX_MTX2x4 loads two rows
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < 4; ++c)
            kept[r][c] = matrix[r][c];
}

const float (*preburst_draw_texture_matrices(uint64_t* ignored))[3][4] {
    if (ignored != NULL)
        *ignored = texture_matrices_ignored;
    return (const float (*)[3][4])texture_matrices;
}

// The game's 3D draws the seams leave undrawn (preburst_draw_left), relaxed.
static uint64_t undrawn;

void preburst_draw_left(void) {
    static int said;
    (void)__atomic_fetch_add(&undrawn, 1, __ATOMIC_RELAXED);
    if (!__atomic_exchange_n(&said, 1, __ATOMIC_RELAXED))
        SL_WARN("preburst.screen", "a chunk strip on the game's path is left undrawn: no seam draws it yet");
}

uint64_t preburst_draws_left(void) { return __atomic_load_n(&undrawn, __ATOMIC_RELAXED); }

// Whether the next draw reads TEV past the state's one stage: a second stage, or the first's use of an indirect stage.
static int tev_past_one(void) { return tev.stage_count > 1 || (tev.indirect_count > 0 && (tev.uses_set & 1u) != 0); }

// The world's tev of the TEV the game set, with the textures bound to the maps its stages and indirect stages read.
// The arrays are filled for the draw and read by it.
static void world_tev(sl_ninja_screen_tev* out, sl_ninja_ginja_stage stages[16], sl_ninja_ginja_texgen texgens[8],
                      sl_ninja_indirect_stage indirects[4], sl_ninja_tev_indirect uses[16]) {
    *out = (sl_ninja_screen_tev){SL_SIZE(sl_ninja_screen_tev), .stage_count = tev.stage_count,
                                 .texgen_count = tev.texgen_count, .indirect_count = tev.indirect_count};
    uint32_t n = 0;
    for (uint32_t s = 1; s < tev.stage_count; s++) {
        if ((tev.stages_set & 1u << s) == 0)
            continue;
        stages[n] = tev.stages[s];
        if (stages[n].mode != SL_NINJA_TEV_PASSCLR && stages[n].texture_map != 0xFF)
            stages[n].texture.texture = preburst_texture_bound(stages[n].texture_map, &stages[n].texture.sampler);
        n++;
    }
    out->stages = n ? stages : NULL;
    out->stage_entries = n;
    n = 0;
    for (uint32_t t = 0; t < tev.texgen_count; t++)
        if (tev.texgens_set & 1u << t)
            texgens[n++] = tev.texgens[t];
    out->texgens = n ? texgens : NULL;
    out->texgen_entries = n;
    for (uint32_t i = 0; i < tev.indirect_count; i++) {
        indirects[i] = tev.indirects[i];
        indirects[i].texture.texture = preburst_texture_bound(indirects[i].texture_map, &indirects[i].texture.sampler);
    }
    out->indirects = tev.indirect_count ? indirects : NULL;
    n = 0;
    for (uint32_t s = 0; s < tev.stage_count; s++)
        if (tev.uses_set & 1u << s)
            uses[n++] = tev.uses[s];
    out->stage_indirects = n ? uses : NULL;
    out->stage_indirect_count = n;
    out->texture_matrices = (const sl_mat34*)preburst_draw_texture_matrices(NULL);
    out->texture_matrix_count = 10;
    memcpy(out->indirect_matrices, tev.matrices, sizeof tev.matrices);
    memcpy(out->indirect_scale_exp, tev.exps, sizeof tev.exps);
    for (uint32_t m = 0; m < PREBURST_TEXTURE_MAPS; m++)
        preburst_texture_bound_size(m, out->map_sizes[m]);
}

void preburst_draw_text(int32_t on) { state.text = on != 0; }

// GX's four swap tables, as GXInit fills them (each the channel red, green, blue and alpha read, 0 red to 3 alpha), and
// the two stage 0 reads its rasterized colour and its texture through (GXSetTevSwapMode's ras_sel and tex_sel).
static uint8_t swap_tables[4][4] = {{0, 1, 2, 3}, {0, 0, 0, 3}, {1, 1, 1, 3}, {2, 2, 2, 3}};
static uint8_t swap_ras, swap_texture;

// The draws' swaps follow the tables and the selection: unswapped while both read each channel as itself.
static void swap_sync(void) {
    static const uint8_t identity[4] = {0, 1, 2, 3};
    memcpy(state.ras_swap, swap_tables[swap_ras], sizeof state.ras_swap);
    memcpy(state.texture_swap, swap_tables[swap_texture], sizeof state.texture_swap);
    state.swapped = memcmp(state.ras_swap, identity, sizeof identity) != 0 ||
                    memcmp(state.texture_swap, identity, sizeof identity) != 0;
}

void preburst_draw_swap_table(int32_t table, int32_t red, int32_t green, int32_t blue, int32_t alpha) {
    if ((uint32_t)table > 3 || (uint32_t)red > 3 || (uint32_t)green > 3 || (uint32_t)blue > 3 || (uint32_t)alpha > 3)
        return;
    uint8_t* swap = swap_tables[table];
    swap[0] = (uint8_t)red;
    swap[1] = (uint8_t)green;
    swap[2] = (uint8_t)blue;
    swap[3] = (uint8_t)alpha;
    swap_sync();
}

void preburst_draw_swap_mode(int32_t ras_table, int32_t texture_table) {
    if ((uint32_t)ras_table > 3 || (uint32_t)texture_table > 3)
        return;
    swap_ras = (uint8_t)ras_table;
    swap_texture = (uint8_t)texture_table;
    swap_sync();
}

// The rectangle of the game's 2D the draws are anchored by (preburst_draw_anchor_window), which the views opened
// meanwhile are tied to (preburst_draw_tie), with the anchor its draws took; the state's UI scale and offset are the
// views' too (seam/view.c).
static float tie[4];
static uint32_t tie_anchor;
static int tied;
// A window that gives no rectangle is anchored by its first draw's (preburst_draw_anchor_by_first_draw), at a UI
// scale of its own or the display's rule.
static int by_first_draw;
static uint32_t first_draw_scale;

// The game's windows laid out on the display (sonarlib's sl_panel_layout, seam/windows.cpp), made at the first use.
// The windows' layer while it is drawn (preburst_windows_layer), counted, and the windows drawing in it
// (preburst_draw_windows); and the object of the layer whose draws outside the windows were last placed, with the
// place of the block its first draw landed in (layer_place_of).
static sl_panel_layout* panels[4];
static int32_t active_viewport;
static uint32_t active_tile_id;
static int layer_open, windows_open, layer_placed, layer_found;
static uint64_t layer_object, layer_frames, last_layer_render_frame;
static sl_panel_place layer_place;

// The anchor is a view's too: the 3D drawn before it changes was drawn under the last one, as the setters of the view's
// state sync first.
void preburst_draw_anchor(int32_t anchor) {
    preburst_view_sync();
    state.anchor = (uint8_t)anchor;
    state.ui_scale = 0;
    state.ui_offset_x = 0;
    state.ui_offset_y = 0;
    tied = 0;
    by_first_draw = 0;
}

void preburst_draw_anchor_by_first_draw(uint32_t ui_scale) {
    preburst_draw_anchor(0);
    by_first_draw = 1;
    first_draw_scale = ui_scale;
}

int32_t preburst_draw_kind(int32_t kind) {
    const int32_t was = state.kind;
    state.kind = (uint8_t)kind;
    return was;
}

static float test_widening = 0.0f;

void preburst_screen_set_widening(float widening) { test_widening = widening; }

void preburst_draw_backdrop_columns(float columns[2]) {
    const float widening = test_widening > 0.0f ? test_widening : sl_render_get_widening();
    columns[0] = 320.0f - 320.0f * widening;
    columns[1] = 320.0f + 320.0f * widening;
}

uint32_t preburst_draw_middle_ui_scale(void) {
    sl_target_layout layout = {SL_SIZE(sl_target_layout)};
    if (sl_render_get_target_layout(&layout) != SL_OK || layout.ui_scale == 0)
        return 100;
    return sl_anchor_ui_scale(SL_ANCHOR_CENTER, layout.ui_scale);
}

void preburst_draw_unordered(int32_t on) { state.unordered = on != 0; }

// The scene's view matrix the draws over the scene were placed by (preburst_seam.h), read by the kit in each draw.
static sl_mat34 scene_view;

void preburst_draw_scene_view(const float (*view)[4]) {
    if (view) {
        memcpy(scene_view.m, view, sizeof scene_view.m);
        state.scene_view = &scene_view;
    } else {
        state.scene_view = NULL;
    }
}

// Ties the draws and the views opened until the next preburst_draw_anchor to the rectangle rect on the frame, at
// anchor, the UI scale ui_scale, 0 for the display's rule, and moved by offset_x and offset_y.
static void tie_to(const float rect[4], uint32_t anchor, uint32_t ui_scale, int32_t offset_x, int32_t offset_y) {
    preburst_draw_anchor((int32_t)anchor);
    state.ui_scale = ui_scale;
    state.ui_offset_x = offset_x;
    state.ui_offset_y = offset_y;
    memcpy(tie, rect, sizeof tie);
    tie_anchor = anchor;
    tied = 1;
}

void preburst_draw_anchor_window(const float position[2], const float size[2]) {
    const float rect[4] = {position[0], position[1], size[0], size[1]};
    const sl_anchor anchor = sl_anchor_of_rect(position[0], position[1], size[0], size[1], frame_width, frame_height);
    tie_to(rect, (uint32_t)anchor, 0, 0, 0);
}

void preburst_draw_anchor_place(const sl_panel_place* place) {
    const float rect[4] = {place->x, place->y, place->width, place->height};
    tie_to(rect, place->anchor, place->ui_scale, place->offset_x, place->offset_y);
}

int preburst_draw_tie(float rect[4], uint32_t* anchor) {
    if (!tied)
        return 0;
    memcpy(rect, tie, sizeof tie);
    *anchor = tie_anchor;
    return 1;
}

sl_panel_layout* preburst_panel_layout_for(int32_t viewport_index) {
    const int32_t slot = viewport_index >= 0 && viewport_index < 4 ? viewport_index : 0;
    if (panels[slot] == NULL)
        panels[slot] = sl_panel_layout_create();
    return panels[slot];
}

sl_panel_layout* preburst_panel_layout(void) { return preburst_panel_layout_for(0); }

void preburst_screen_set_tile(int32_t x, int32_t y, uint32_t width, uint32_t height, uint32_t tile_id) {
    state.tile = (sl_rect){x, y, width, height};
    active_tile_id = tile_id;
}

void preburst_screen_set_viewport(int32_t viewport_index) {
    active_viewport = viewport_index >= 0 && viewport_index < 4 ? viewport_index : 0;
    layer_placed = 0;
}

void preburst_windows_layer(int32_t on) {
    layer_open = on != 0;
    layer_placed = 0;
    if (on) {
        const uint64_t rf = preburst_frame_count();
        if (rf == 0 || rf != last_layer_render_frame) {
            last_layer_render_frame = rf;
            layer_frames++;
            for (int i = 0; i < 4; i++)
                if (panels[i] != NULL)
                    sl_panel_layout_begin(panels[i]);
            sl_panel_layout_begin(preburst_panel_layout_for(0));
        }
    }
}

uint64_t preburst_windows_frame(void) { return layer_frames; }

void preburst_draw_windows(int32_t on) { windows_open = on != 0; }

const sl_ninja_screen_state* preburst_screen_state(void) { return &state; }

// --- The draws ----------------------------------------------------------------------------------------------------

// The kit's primitive for GXBegin's, or -1 for one the screen does not draw.
static int primitive_of(int32_t gx) {
    switch (gx) {
    case 0x80: return SL_NINJA_SCREEN_QUADS;
    case 0x90: return SL_NINJA_SCREEN_TRIANGLES;
    case 0x98: return SL_NINJA_SCREEN_TRIANGLE_STRIP;
    case 0xA0: return SL_NINJA_SCREEN_TRIANGLE_FAN;
    case 0xA8: return SL_NINJA_SCREEN_LINES;
    case 0xB0: return SL_NINJA_SCREEN_LINE_STRIP;
    default: return -1;
    }
}

preburst_screen_vertex* preburst_screen_begin(int32_t gx_primitive, uint32_t count) {
    open_count = 0;
    if (count == 0 || preburst_distance_muted())
        return NULL;
    // A draw after the copy goes to the next frame, as GX's goes to the EFB the copy cleared, which the next copy
    // shows.
    preburst_frame_begin();
    // The 3D drawn before it goes before it, in the scene's view, and the 3D drawn after it in a view after it.
    preburst_view_screen();
    const int primitive = primitive_of(gx_primitive);
    const char* why = primitive < 0                   ? "a primitive GX does not take"
                      : count > 65535                 ? "more than 65535 vertices"
                      : preburst_frame_open() == NULL ? "the render module gave no frame"
                                                      : NULL;
    if (why != NULL) {
        if (dropped++ == 0)
            SL_WARN("preburst.screen", "a draw of %u vertices of primitive 0x%02x is dropped: %s", count,
                    (unsigned)gx_primitive, why);
        return NULL;
    }
    if (count > capacity) {
        uint32_t grown = capacity ? capacity : 64;
        while (grown < count)
            grown *= 2;
        sl_ninja_screen_vertex* more = realloc(vertices, grown * sizeof *more);
        if (more == NULL) {
            dropped++;
            return NULL;
        }
        vertices = more;
        capacity = grown;
    }
    memset(vertices, 0, count * sizeof *vertices);
    open_count = count;
    open_primitive = (sl_ninja_screen_primitive)primitive;
    return (preburst_screen_vertex*)vertices;
}

// The kit's object, made at the first draw: 0 when it cannot be made.
static int made(void) {
    if (screen == NULL) {
        const sl_ninja_screen_desc desc = {SL_SIZE(sl_ninja_screen_desc), .frame_width = frame_width,
                                           .frame_height = frame_height};
        screen = sl_ninja_screen_create(&desc);
    }
    return screen != NULL;
}

// The state's texture: map 0's when the draw is textured, else none. 0 when it is textured and its texels make no
// texture, which draws with the vertex color alone.
static int bind_texture(void) {
    state.texture = (sl_texture){0};
    memset(&state.sampler, 0, sizeof state.sampler);
    return !textured || (state.texture = preburst_texture_bound(0, &state.sampler)).id != 0;
}

// The rectangle on the frame of count vertices drawn in the state: each through the position matrix, the projection
// and the viewport with the scissor offset taken off, as the kit places them. 0 when one is behind the eye.
static int frame_rect(const sl_ninja_screen_vertex* v, uint32_t count, float position[2], float size[2]) {
    const sl_mat34* m = &state.position;
    const sl_mat44* p = &state.projection;
    const float vx = state.viewport.x - (float)(state.scissor_offset_x & ~1);
    const float vy = state.viewport.y - (float)(state.scissor_offset_y & ~1);
    float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
    for (uint32_t i = 0; i < count; i++) {
        float eye[4] = {0.0f, 0.0f, 0.0f, 1.0f}, clip[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        for (int r = 0; r < 3; r++)
            eye[r] = m->m[r][0] * v[i].position[0] + m->m[r][1] * v[i].position[1] + m->m[r][2] * v[i].position[2] +
                     m->m[r][3];
        for (int r = 0; r < 4; r++)
            clip[r] = p->m[r][0] * eye[0] + p->m[r][1] * eye[1] + p->m[r][2] * eye[2] + p->m[r][3] * eye[3];
        if (!(clip[3] > 0.0f))
            return 0;
        const float x = vx + (clip[0] / clip[3] + 1.0f) * 0.5f * state.viewport.width;
        const float y = vy + (1.0f - clip[1] / clip[3]) * 0.5f * state.viewport.height;
        x0 = i == 0 || x < x0 ? x : x0;
        y0 = i == 0 || y < y0 ? y : y0;
        x1 = i == 0 || x > x1 ? x : x1;
        y1 = i == 0 || y > y1 ? y : y1;
    }
    position[0] = x0;
    position[1] = y0;
    size[0] = x1 - x0;
    size[1] = y1 - y0;
    return 1;
}

// The place a draw of count vertices takes that an object of the windows' layer makes outside the windows, centered and
// tied to no window: the place of the block the object's first such draw lands in, its rectangle's middle within the
// block's (sl_panel_layout_place_rect), as a press's flash the game places from a palette's place on the console's
// frame lands on the palette. 0 for one that lands in none, or before any block.
static int layer_place_of(uint32_t count, sl_panel_place* place) {
    sl_panel_layout* const active_panels = panels[active_viewport];
    if (!layer_open || windows_open || active_panels == NULL || state.anchor != 0 || tied || by_first_draw ||
        state.kind != SL_NINJA_SCREEN_AUTOMATIC)
        return 0;
    const uint64_t object = preburst_object_open();
    if (!layer_placed || object != layer_object) {
        float position[2], size[2];
        layer_placed = 1;
        layer_object = object;
        layer_found = frame_rect(vertices, count, position, size);
        if (layer_found) {
            if (state.tile.width > 0 && state.tile.height > 0) {
                position[0] -= (float)state.tile.x;
                position[1] -= (float)state.tile.y;
            }
            layer_found =
                sl_panel_layout_place_rect(active_panels, position[0], position[1], size[0], size[1], &layer_place);
        }
    }
    if (layer_found)
        *place = layer_place;
    return layer_found;
}

// --- The game's UI at a point of the scene --------------------------------------------------------------------------

// The point the open object last projected in its render (preburst_draw_scene_point), and the object, tile and frame
// it was projected in; 0 for none, or one behind the eye.
static float scene_point[2];
static uint64_t scene_point_object, scene_point_frame;
static uint32_t scene_point_tile;
static int scene_pointed;

// The objects whose draws are in the scene, each with the rectangle on the frame its draws took in the frame before and
// in this one (x0, y0, x1, y1), and the point they are scaled about this frame. Keyed by (object, tile) so the same
// object rendered across multiple split-screen tiles keeps each tile's projected point independent. An entry is free
// when its object drew in neither frame; with none free, an object's draws are the game's 2D as before.
enum { scene_kept = 64 };
typedef struct scene_object {
    uint64_t object; // its place (preburst_object_open)
    uint64_t frame;  // the frame of its last draw
    uint32_t tile;   // active_tile_id
    float before[4], now[4];
    int boxed, boxing; // whether before and now hold a rectangle
    int set;           // whether about is this frame's
    float about[2];
} scene_object;
static scene_object scene_objects[scene_kept];
static uint32_t scene_objects_used;

void preburst_draw_scene_point(const float point[2], int32_t in_front) {
    const uint64_t object = preburst_object_open();
    if (object == 0)
        return;
    scene_pointed = in_front != 0 && isfinite(point[0]) && isfinite(point[1]);
    scene_point[0] = point[0];
    scene_point[1] = point[1];
    scene_point_object = object;
    scene_point_tile = active_tile_id;
    scene_point_frame = preburst_frame_count();
}

// The entry of (object, tile), or with make a free one for it; NULL for none.
static scene_object* scene_object_of(uint64_t object, uint32_t tile_id, uint64_t frame, int make) {
    scene_object* free_one = NULL;
    for (uint32_t i = 0; i < scene_kept; i++) {
        scene_object* o = &scene_objects[i];
        if (o->object == object && o->tile == tile_id && o->frame + 1 >= frame)
            return o;
        if (free_one == NULL && (o->object == 0 || o->frame + 1 < frame))
            free_one = o;
    }
    if (!make || free_one == NULL)
        return NULL;
    if (free_one->object == 0)
        scene_objects_used++;
    *free_one = (scene_object){.object = object, .frame = frame, .tile = tile_id};
    return free_one;
}

// The point a draw of count vertices is scaled about as the game's UI at a point of the scene: the game's 2D, centered,
// tied to no window and of the automatic kind, of an object that projected a point before the eye in its render this
// frame, or whose draws were in the scene in the frame before. Each object's draws take one point a frame, fixed at its
// first: the nearest to the point it projected of the rectangle its draws took in the frame before, or the point
// itself without one; an object that projected none this frame keeps the last frame's. 0 for any other draw.
static int scene_place_of(uint32_t count, float about[2]) {
    if (state.kind != SL_NINJA_SCREEN_AUTOMATIC || state.anchor != 0 || tied || by_first_draw)
        return 0;
    if (!scene_pointed && scene_objects_used == 0)
        return 0;
    const uint64_t object = preburst_object_open();
    if (object == 0)
        return 0;
    const uint64_t frame = preburst_frame_count();
    const int pointed = scene_pointed && scene_point_object == object && scene_point_tile == active_tile_id &&
                        scene_point_frame == frame;
    scene_object* o = scene_object_of(object, active_tile_id, frame, pointed);
    if (o == NULL)
        return 0;
    if (o->frame != frame) {
        // The object's first draw this frame: the rectangle its draws took in the last one.
        o->boxed = o->boxing && o->frame + 1 == frame;
        memcpy(o->before, o->now, sizeof o->before);
        o->boxing = 0;
        o->set = 0;
        o->frame = frame;
    }
    if (!o->set) {
        if (pointed) {
            o->about[0] = scene_point[0];
            o->about[1] = scene_point[1];
            for (int i = 0; o->boxed && i < 2; i++)
                o->about[i] = o->about[i] < o->before[i]       ? o->before[i]
                              : o->about[i] > o->before[i + 2] ? o->before[i + 2]
                                                               : o->about[i];
        } else if (!o->boxed) {
            o->object = 0;
            if (scene_objects_used > 0)
                scene_objects_used--;
            return 0;
        }
        o->set = 1;
    }
    float position[2], size[2];
    if (frame_rect(vertices, count, position, size)) {
        // Keep the stored box in state.viewport coordinates (matching preburst_draw_project / scene_point) even when
        // a split-screen tile uses a non-zero GX scissor box offset (2P top/bottom).
        position[0] += (float)(state.scissor_offset_x & ~1);
        position[1] += (float)(state.scissor_offset_y & ~1);
        const float box[4] = {position[0], position[1], position[0] + size[0], position[1] + size[1]};
        for (int i = 0; i < 2; i++) {
            o->now[i] = o->boxing && o->now[i] < box[i] ? o->now[i] : box[i];
            o->now[i + 2] = o->boxing && o->now[i + 2] > box[i + 2] ? o->now[i + 2] : box[i + 2];
        }
        o->boxing = 1;
    }
    memcpy(about, o->about, sizeof o->about);
    return 1;
}

void preburst_screen_end(void) {
    const uint32_t count = open_count;
    open_count = 0;
    sl_frame* frame = preburst_frame_open();
    if (count == 0 || frame == NULL)
        return;
    if (by_first_draw) {
        float position[2], size[2];
        by_first_draw = 0;
        if (frame_rect(vertices, count, position, size)) {
            const float rect[4] = {position[0], position[1], size[0], size[1]};
            const int tiled = state.tile.width > 0 && state.tile.height > 0;
            const float ax = tiled ? position[0] - (float)state.tile.x : position[0];
            const float ay = tiled ? position[1] - (float)state.tile.y : position[1];
            const uint32_t fw = tiled ? state.tile.width : frame_width;
            const uint32_t fh = tiled ? state.tile.height : frame_height;
            tie_to(rect, (uint32_t)sl_anchor_of_rect(ax, ay, size[0], size[1], fw, fh), first_draw_scale, 0, 0);
        }
    }
    float about[2];
    const int scened = scene_place_of(count, about);
    sl_panel_place place;
    const int placed = !scened && layer_place_of(count, &place);
    if (!made()) {
        dropped++;
        return;
    }
    if (!bind_texture())
        untextured++;
    // A copy of the frame the host did not make is not the console's texels: the draw is not drawn (seam/view.c).
    if (textured && !preburst_texture_held(0))
        return;
    // The game's UI at a point of the scene is the kit's kind for it, about its point (scene_place_of), for the draw
    // alone. A draw the windows' layer places by a block takes the block's anchor, UI scale and offset for itself; the
    // state's stay the middle's.
    const uint8_t kept = state.anchor;
    if (scened) {
        state.kind = SL_NINJA_SCREEN_IN_SCENE;
        memcpy(state.point, about, sizeof state.point);
    }
    if (placed) {
        state.anchor = (uint8_t)place.anchor;
        state.ui_scale = place.ui_scale;
        state.ui_offset_x = place.offset_x;
        state.ui_offset_y = place.offset_y;
    }
    const sl_result result = sl_ninja_screen_draw(screen, frame, &state, open_primitive, vertices, count);
    if (result == SL_ERROR_INVALID_ARGUMENT || result == SL_ERROR_OUT_OF_MEMORY) {
        if (dropped++ == 0)
            SL_WARN("preburst.screen", "a draw of %u vertices is dropped: %s", count, sl_result_string(result));
    } else {
        drawn++;
        text += state.text != 0;
        left += (state.anchor & 3) == SL_ANCHOR_LEFT;
        right += (state.anchor & 3) == SL_ANCHOR_RIGHT;
        edges += state.kind == SL_NINJA_SCREEN_EDGES;
        over += state.kind == SL_NINJA_SCREEN_OVER_SCENE;
        in_scene += scened;
        backdrops += state.kind >= SL_NINJA_SCREEN_BACKDROP;
    }
    if (scened)
        state.kind = SL_NINJA_SCREEN_AUTOMATIC;
    if (placed) {
        state.anchor = kept;
        state.ui_scale = 0;
        state.ui_offset_x = 0;
        state.ui_offset_y = 0;
    }
}

sl_result preburst_screen_draw_world(sl_view view, const sl_mat34* camera, uint64_t id, uint32_t line_width,
                                     int32_t gx_primitive, const preburst_screen_vertex* vertices, uint32_t count,
                                     int* untextured_out) {
    *untextured_out = 0;
    sl_frame* frame = preburst_frame_open();
    const int primitive = primitive_of(gx_primitive);
    if (frame == NULL || primitive < 0 || !made())
        return SL_ERROR_INVALID_ARGUMENT;
    *untextured_out = !bind_texture();
    sl_ninja_screen_world world = {SL_SIZE(sl_ninja_screen_world), .view = camera, .id = id, .line_width = line_width,
                                   .cls = SL_DRAW_CLASS_EFFECT};
    sl_ninja_screen_tev t;
    sl_ninja_ginja_stage stages[16];
    sl_ninja_ginja_texgen texgens[8];
    sl_ninja_indirect_stage indirects[4];
    sl_ninja_tev_indirect uses[16];
    if (tev_past_one()) {
        world_tev(&t, stages, texgens, indirects, uses);
        world.tev = &t;
    }
    const sl_result result =
        sl_ninja_screen_draw_world(screen, frame, view, &world, &state, (sl_ninja_screen_primitive)primitive,
                                   (const sl_ninja_screen_vertex*)vertices, count);
    tev_draws += result == SL_OK && world.tev != NULL;
    return result;
}

uint64_t preburst_screen_tev_draws(void) { return tev_draws; }

uint64_t preburst_screen_drawn(void) { return drawn; }

void preburst_screen_flush(void) {
    if (screen != NULL)
        (void)sl_ninja_screen_flush(screen);
}

void preburst_screen_frame_end(void) {
    state.tile = (sl_rect){0, 0, 0, 0};
    active_tile_id = 0;
    active_viewport = 0;
    sl_ninja_screen_end_frame(screen);
    preburst_texture_frame_end();
}

void preburst_screen_get_counts(preburst_screen_counts* out) {
    sl_ninja_screen_stats stats = {SL_SIZE(sl_ninja_screen_stats)};
    (void)sl_ninja_screen_get_stats(screen, &stats);
    *out = (preburst_screen_counts){.draws = stats.draws,
                                    .text = text,
                                    .left = left,
                                    .right = right,
                                    .edges = edges,
                                    .over = over,
                                    .in_scene = in_scene,
                                    .backdrops = backdrops,
                                    .dropped = dropped,
                                    .refused = stats.refused,
                                    .runs = stats.runs,
                                    .views = stats.views,
                                    .untextured = untextured,
                                    .stale = preburst_texture_stale()};
}
