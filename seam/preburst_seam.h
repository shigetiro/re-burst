// SPDX-License-Identifier: GPL-3.0-or-later
// The seams' functions that the overrides and the adapter call, with C linkage. An override of kind `seam` reaches
// sonarlib through them, and one of kind `portability` reaches anything beyond the console's arithmetic through them
// (CONTRIBUTING.md). The game's units find this header on their include path (CMakeLists.txt). It takes only
// <stdint.h>, so every game unit, C or C++, can include it.
#ifndef PREBURST_SEAM_H
#define PREBURST_SEAM_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// --- The frame (seam/frame.c) -------------------------------------------------------------------------------------

// Begins the game's frame and adds its view: the render mode's whole frame, cleared to the copy clear color the game
// last set (GXSetCopyClear) and to the far depth. A frame already open stays open, as the game's load screens begin
// again before they present, and its draws after a copy have opened it (preburst_screen_begin). Nothing happens when
// the render module refuses a frame. The game's thread.
void preburst_frame_begin(void);
// Submits the open frame, as GX's copy to the display: with no frame open, a frame begun with nothing drawn, which
// shows the clear the last copy left. Then begins the draw distance's next frame (preburst_distance_frame). The game's
// thread.
void preburst_frame_end(void);
// The game's present interval, in retraces: the runtime ticks once each `interval` retraces, so that each tick is one
// of the game's frames. An interval below 1 is taken as 1. Any thread.
void preburst_frame_set_interval(int32_t interval);
// Ends the game's frame in time: waits until the runtime's next tick is due and begins it (sl_tick_wait), so each of
// the game's frames is one tick at any present interval, in a window and headless alike. The game's thread.
void preburst_frame_wait(void);
// Hands each frame submitted from now on to sonarlib's goldens (sonar/dev/goldens.h), after its submit, with two keys:
// `phase`, the main loop's phase it was drawn in (preburst_phase_current), and `frame`, its number from 1
// (preburst_frame_count), and the whole 640 x 480 frame as what the display shows. The adapter's --goldens, after
// sl_goldens_open and before the game's thread starts.
void preburst_frame_goldens(void);
// Calls `submitted` on the game's thread after each frame's submit from now on, after the goldens' capture: the
// adapter's --measure hands the frame to sonarlib's measured run there (sonar/dev/measure.h). NULL calls nothing. The
// adapter, before the game's thread starts.
void preburst_frame_on_submit(void (*submitted)(void));
// The frames submitted since the start. Any thread.
uint64_t preburst_frame_count(void);

// --- The video and the system (seam/video.c) ----------------------------------------------------------------------

// The SDK's render modes, each named by the GXRenderModeObj the game names: sonarlib's dolphin_sdk kit's
// (sonar/kit/dolphin_sdk/render_mode.h), in its order.
enum {
    PREBURST_RENDER_MODE_NTSC_480_INT_DF,    // GXNtsc480IntDf
    PREBURST_RENDER_MODE_NTSC_480_INT,       // GXNtsc480Int
    PREBURST_RENDER_MODE_NTSC_480_PROG,      // GXNtsc480Prog
    PREBURST_RENDER_MODE_MPAL_480_INT_DF,    // GXMpal480IntDf
    PREBURST_RENDER_MODE_PAL_528_INT_DF,     // GXPal528IntDf
    PREBURST_RENDER_MODE_EURGB60_480_INT_DF, // GXEurgb60Hz480IntDf
    PREBURST_RENDER_MODES
};
// The render mode `id`, a PREBURST_RENDER_MODE_*, as the game's GXRenderModeObj holding the SDK's values, or NULL past
// the last. It is the game's to write, as the SDK's modes are, and each id gives the same mode at every call. The
// first call fills the modes, so a static initializer may make it; the game's thread after that.
void* preburst_render_mode(uint32_t id);
// GXAdjustForOverscan's: the game's GXRenderModeObj `in` adjusted for `hor` pixels of overscan on each side and `ver`
// lines above and below, into `out`, which may be `in`.
void preburst_adjust_for_overscan(const void* in, void* out, uint16_t hor, uint16_t ver);
// GXGetTexBufferSize's: the bytes a texture of the GXTexFmt `format` takes in the console's memory, with max_lod
// levels for a mipmap of 1. Any thread.
uint32_t preburst_texture_buffer_size(uint16_t width, uint16_t height, uint32_t format, uint8_t mipmap,
                                      uint8_t max_lod);
// GXSetCopyClear's: the color and depth each frame clears to (seam/frame.c, seam/view.c), the depth's low 24 bits, all
// the EFB keeps and the copy clear's register holds. The game's thread, as the next.
void preburst_copy_clear_set(uint8_t r, uint8_t g, uint8_t b, uint8_t a, uint32_t depth);
// The copy clear the game last set: RGBA, and the depth in the EFB's 24 bits. GXInit's dark gray, 64, 64, 64 and 255,
// and the far depth, 0xFFFFFF, before the game sets it. Either pointer may be NULL.
void preburst_copy_clear(uint8_t rgba[4], uint32_t* depth);
// GXInit's reset of what the seams hold of GX's state: the copy clear (preburst_copy_clear), the channels' colors
// (preburst_channels_init) and the fog (preburst_fog_init), with none of them counted. GXInit loads no light, so the
// lights' slots keep what they hold. The draws' state (seam/screen.c) starts at GXInit's values, and the game calls
// GXInit once, at boot, before it draws (init_gx_display). The game's thread.
void preburst_system_init(void);
// Loads the DOL-embedded font slices (game:preburst/lobby_font_texture.prs and game:preburst/debug_font_texture.i4)
// from the mounted game: package when built without a local DOL split. Main thread, after mounting game:.
void preburst_load_dol_assets(void);

// --- The lights and the channels' colors (seam/lights.c) ---------------------------------------------------------

// The game's lights, which the SDK's GXInitLight* compute into the game's light object (its GXLightObj, the SDK's 64
// bytes: three reserved words, the color, the angle and distance attenuation, the position and the direction) and
// GXLoadLightObjImm loads into one of the hardware's 8 light slots. The overrides of the game's light functions hand
// them here instead, each with the arguments it gave GX, and `object` is the game's light object, which each init
// writes as the SDK's does and counts as one. The values are the SDK's bit for bit, the attenuation by formats/gx
// (sonar/fmt/gx/light.h) with the console's cosine, and a slot holds what the hardware's light registers read: the
// game's values in its eye space, the view at the time it computed them, which preburst_lights_record turns to the
// world for the draws on the kits. The game's thread, as every function of the lights and the channels.
void preburst_light_color(void* object, uint8_t r, uint8_t g, uint8_t b, uint8_t a); // GXInitLightColor's
void preburst_light_position(void* object, float x, float y, float z);               // GXInitLightPos's
// GXInitLightDir's: the direction negated, as the SDK stores it and the hardware lights along it.
void preburst_light_direction(void* object, float x, float y, float z);
// GXInitLightSpot's, of the GXSpotFn `function`: a cutoff of 0 or less or over 90 degrees turns the spot off.
void preburst_light_spot(void* object, float cutoff, uint32_t function);
// GXInitLightDistAttn's, of the GXDistAttnFn `function`.
void preburst_light_distance(void* object, float ref_distance, float ref_brightness, uint32_t function);
void preburst_light_attenuation(void* object, float k0, float k1, float k2); // GXInitLightAttnK's
// GXLoadLightObjImm's: the object's values into the slot of `light`, GX_LIGHT0 to GX_LIGHT7's bit, or slot 0 for any
// other value, as the SDK's. A load of the values the slot holds changes nothing.
void preburst_light_load(const void* object, uint32_t light);
// A slot's light as the hardware's registers hold it.
typedef struct preburst_light {
    uint8_t color[4];              // RGBA
    float angle_attenuation[3];    // a0 to a2
    float distance_attenuation[3]; // k0 to k2
    float position[3];
    float direction[3]; // stored negated
    uint32_t changes;   // the loads into the slot that changed it: 0 for one never loaded
} preburst_light;
// The light in slot `slot`, 0 to 7, as the last load left it; NULL past 7.
const preburst_light* preburst_light_slot(uint32_t slot);
// The lighting channels' ambient and material color registers, which GXSetChanAmbColor and GXSetChanMatColor write,
// of `channel`, a GXChannelID: COLOR0 and COLOR1 set red, green and blue and keep the alpha, ALPHA0 and ALPHA1 set the
// alpha alone, and COLOR0A0 and COLOR1A1 set all four. Any other channel changes nothing. Each call counts as one.
void preburst_channel_ambient(uint32_t channel, uint8_t r, uint8_t g, uint8_t b, uint8_t a);
void preburst_channel_material(uint32_t channel, uint8_t r, uint8_t g, uint8_t b, uint8_t a);
// The channels' colors, channel 0's then 1's, RGBA, the alpha the alpha channel's. GXInit's black ambient, with alpha
// 0, and white material before the game sets them. Either pointer may be NULL.
void preburst_channel_colors(uint8_t ambient[2][4], uint8_t material[2][4]);
// GXInit's channel colors: black ambient, with alpha 0, and white material, on both channels. Nothing is counted.
void preburst_channels_init(void);
// The frame ends (seam/frame.c): each slot's values drawn with in it are counted, held or between.
void preburst_lights_frame_end(void);
// What the lights' seam counted since the start (the adapter's "preburst_lights:" line).
typedef struct preburst_lights_counts {
    uint64_t draws;   // draws on the kits that took the lights
    uint64_t lights;  // the frames' lights they made
    uint64_t refused; // those a frame refused, or whose view could not be inverted
    uint64_t inits;   // the inits of light objects
    uint64_t loads;   // the loads into slots
    uint64_t changed; // those that changed their slot's values
    uint64_t held;    // per frame, the slots drawn with one value through it
    uint64_t between; // per frame, the slots drawn with more than one, changed between draws
    uint64_t values;  // the values those slots were drawn with, together
    uint64_t colors;  // the channels' color writes
} preburst_lights_counts;
void preburst_lights_get_counts(preburst_lights_counts* out);

// The scene's fog, which the game's fog functions (apply_scene_fog, TFogCtrl::apply_fog_entry) hand here with no GX,
// each with the arguments it gave GX: the registers are the SDK's bit for bit, by formats/gx (sonar/fmt/gx/fog.h), and
// the fog the draws on the kits take is what the hardware reads of them. The game's thread, as every function of the
// fog.
// GXSetFog's: the fog of `type`, a GXFogType, from `startz` to `endz` in a projection whose near and far planes are
// `nearz` and `farz`, in the color r, g, b. Each call counts as one.
void preburst_fog_set(uint32_t type, float startz, float endz, float nearz, float farz, uint8_t r, uint8_t g,
                      uint8_t b);
// GXInitFogAdjTable's: the range adjustment's table, into the game's table (its GXFogAdjTable's entries), for a frame
// `width` pixels wide and the projection `projection`.
void preburst_fog_range_table(uint16_t table[10], uint16_t width, const float projection[4][4]);
// GXSetFogRangeAdj's: the range adjustment on when bit 0 of `enable` is set, about the frame's column `center`, with
// `table` (preburst_fog_range_table's), which only a nonzero enable writes. Each call counts as one.
void preburst_fog_range(uint8_t enable, uint16_t center, const uint16_t table[10]);
// GXInit's fog: none, from depths 0 to 1 with planes at 0.1 and 1, black, and no range adjustment, its table zero.
// Nothing is counted.
void preburst_fog_init(void);
// The fog as the hardware's registers hold it.
typedef struct preburst_fog {
    // The register's function: 0 none, 2 linear (1 and 3 too, which GX takes as linear), 4 exponential, 5 its square, 6
    // reverse exponential and 7 its square. This SDK writes the projection bit 0 and the type in 3 bits, so the
    // orthographic types fog as their perspective ones.
    uint32_t function;
    float a;              // GXSetFog's A over 2 to b_shift, with the register's 11 mantissa bits
    float c;              // GXSetFog's C, the same way
    uint32_t b_magnitude; // B's mantissa in 24 bits
    uint32_t b_shift;     // B's exponent plus 1, in 5 bits
    uint8_t color[3];     // RGB
    uint8_t range;        // 1: the range adjustment is on
    int16_t range_center; // its center as the register keeps it, 10 bits over -342
    uint16_t range_k[10]; // its table in the table's order, 12 bits each, as its registers keep it
    uint32_t changes;     // the calls of preburst_fog_set and preburst_fog_range that changed it
} preburst_fog;
// The fog; GXInit's (preburst_fog_init) before the game sets it.
const preburst_fog* preburst_fog_state(void);
// What the fog's seam counted since the start (the adapter's "preburst_lights:" line).
typedef struct preburst_fog_counts {
    uint64_t fogs;    // calls of preburst_fog_set
    uint64_t fog_set; // those that changed the fog
    uint64_t ranges;  // calls of preburst_fog_range
} preburst_fog_counts;
void preburst_fog_get_counts(preburst_fog_counts* out);

// --- The draws' state (seam/screen.c) ----------------------------------------------------------------------------

// The GX state the game's draws are drawn in. Each override that substitutes one of the game's GX state calls hands the
// state to these, in GX's own values (dolphin/gx.h's, which sonarlib's formats/gx numbers alike), and the screen's
// draws read it; the port has no GX state. Until the game sets it, it is GXInit's: no blend, with SRCALPHA and
// INVSRCALPHA; depth tested LEQUAL and written, before texturing; every fragment kept by the alpha test; back faces
// culled; a 640 x 480 viewport and scissor; identity position and orthographic projection matrices; and the vertex
// color alone. The game's thread, as every function below.

// GXSetBlendMode's mode, source and destination factors and logic op.
void preburst_draw_blend(int32_t mode, int32_t source, int32_t destination, int32_t logic_op);
// GXSetZMode's test, compare and write.
void preburst_draw_depth(int32_t test, int32_t compare, int32_t write);
// GXSetZCompLoc's: 1 tests depth before texturing.
void preburst_draw_early_depth(int32_t early);
// GXSetAlphaCompare's two compares and references and how they combine.
void preburst_draw_alpha_compare(int32_t compare0, int32_t reference0, int32_t op, int32_t compare1,
                                 int32_t reference1);
// GXSetCullMode's mode.
void preburst_draw_cull(int32_t mode);
// GXSetViewport's: left, top, width and height in the frame's pixels, near and far.
void preburst_draw_viewport(float left, float top, float width, float height, float near_z, float far_z);
// GXSetScissor's: left, top, width and height in the frame's pixels.
void preburst_draw_scissor(uint32_t left, uint32_t top, uint32_t width, uint32_t height);
// GXSetScissorBoxOffset's.
void preburst_draw_scissor_offset(int32_t x, int32_t y);
// The position matrix the vertices are drawn through: GXLoadPosMtxImm's, to the matrix GXSetCurrentMtx makes current.
void preburst_draw_position_matrix(const float matrix[3][4]);
// GXSetProjection's matrix and type: 1 GX_ORTHOGRAPHIC, 0 GX_PERSPECTIVE.
void preburst_draw_projection(const float matrix[4][4], int32_t orthographic);
// The point of the scene through matrix (a position matrix) to the frame by the projection and viewport the draws
// hold (preburst_draw_projection, preburst_draw_viewport), as GXProject places it: out[0] its column and out[1] its
// row in the frame's pixels. Returns 1 when the point lies before the eye: any point of an orthographic projection, a
// perspective one's with the eye's z below 0, as the camera looks down -z.
int32_t preburst_draw_project(const float matrix[3][4], const float point[3], float out[2]);
// The one TEV stage the screen's draws take: 1 the texture of map 0 times the vertex color (GX_MODULATE), 0 the
// vertex color alone (GX_PASSCLR). It sets one TEV stage, as the game's one-stage setups set it. A stage 0 of
// preburst_draw_tev_stage sets that stage's map and mode instead: GX_DECAL draws map 0's texture over the vertex color
// by the texture's alpha, the vertex alpha kept.
void preburst_draw_textured(int32_t textured);
// GX's TEV past that one stage, which the game's 3D strips (seam/strip.cpp; step 17j) and its Ginja draws
// (seam/chunk.cpp) are drawn through: the telepipe's and the refractions' second stage, which samples the scene's
// capture (preburst_view_capture) through a projected matrix, its coordinates offset by an indirect lookup, and the
// shadow receivers' and the floor reflection's. Each call takes its GX call's arguments, in GX's values, and is held as
// GX holds its registers: a stage, generator or use set once is read by every draw of enough stages after it. A Ginja
// draw reads the stages and generators under the render flag 0x80000 with Ginja's post counts, after each record's,
// and the uses of the indirect stages by its records' stages, each as they stand when the console would draw it. A
// call with an argument out of GX's range changes nothing. Stage 0 is the one stage above, which
// preburst_draw_textured sets again: a call for it sets the state's map and mode, which the screen's 2D reads, and
// none of the rest. GXSetNumTevStages' and GXSetNumTexGens' counts,
// 1 and 1 until set.
void preburst_draw_tev_counts(int32_t stages, int32_t texgens);
// GXSetTevOrder's stage, coordinates, map and channel (0xFF each for none) with GXSetTevOp's mode, a
// sl_ninja_tev_mode (sonarlib's kits/ninja/ninja.h): GX_MODULATE 0, GX_DECAL 1, GX_BLEND 2, GX_REPLACE 3, GX_PASSCLR 4.
void preburst_draw_tev_stage(int32_t stage, int32_t texcoord, int32_t map, int32_t channel, int32_t mode);
// GXSetTexCoordGen's coordinates, function, source and matrix, with no normalizing and GX_PTIDENTITY.
void preburst_draw_texgen(int32_t texcoord, int32_t function, int32_t source, int32_t matrix);
// GXSetNumTexGens' count alone, 0 to 8, which the screen's setups set (clear_tex_gens, setup_tex_gen): the texture
// coordinates the console makes for each vertex. A generator past it is not read.
void preburst_draw_texgen_count(int32_t texgens);
// GXLoadTexMtxImm's: the game's matrix loaded to texture matrix id, GX_TEXMTX0 to GX_TEXMTX9 (30 + 3k), of type
// GX_MTX3x4 (0) or GX_MTX2x4 (1), which loads two rows and keeps row 2. A load of another id is counted as ignored:
// no texture generator of a draw on the kits names one.
void preburst_draw_texture_matrix(int32_t id, const float (*matrix)[4], int32_t type);
// The texture matrices 0 to 9 the game last loaded, matrix k from id 30 + 3k, each the identity until loaded; the
// loads of other ids are counted into *ignored when it is not NULL. The screen's 3D strips and the Ginja draws
// (seam/chunk.cpp) read them.
const float (*preburst_draw_texture_matrices(uint64_t* ignored))[3][4];
// A 3D draw of the game's that no seam draws: the strips of a chunk model the chunk draws' seam leaves to the game's
// lines (preburst_chunk_leaf), each counted, the first logged once. The scene's view (seam/view.c) opens a core view
// when it finds the count grown, as for any draw, and the lights' seam counts the draws by it. Any thread.
void preburst_draw_left(void);
// The draws preburst_draw_left counted since the start. Any thread.
uint64_t preburst_draws_left(void);
// GXSetNumIndStages' count, 0 until set.
void preburst_draw_indirect_stages(int32_t count);
// GXSetIndTexOrder's indirect stage, coordinates and map, with GXSetIndTexCoordScale's scales.
void preburst_draw_indirect(int32_t ind_stage, int32_t texcoord, int32_t map, int32_t scale_s, int32_t scale_t);
// GXSetTevIndirect's arguments, which GXSetTevIndWarp and the rest make: a stage's use of an indirect stage.
void preburst_draw_tev_indirect(int32_t stage, int32_t ind_stage, int32_t format, int32_t bias, int32_t matrix,
                                int32_t wrap_s, int32_t wrap_t, int32_t add_prev, int32_t utc_lod, int32_t alpha);
// GXSetTevDirect's: the stage uses no indirect stage.
void preburst_draw_tev_direct(int32_t stage);
// GXSetIndTexMtx's: matrix GX_ITM_0 to GX_ITM_2 (1 to 3), its floats and its scale exponent.
void preburst_draw_indirect_matrix(int32_t matrix, const float m[2][3], int32_t exp);
// 1 while the game draws a font's glyphs, which the draws then carry as text (SL_DRAW_TEXT), for a sink that draws
// text its own way; 0 after. Each override of one of the game's functions that draws glyphs sets it around them.
void preburst_draw_text(int32_t on);
// GXSetTevSwapModeTable's: the channel each of red, green, blue and alpha reads in swap table table (0 to 3), 0 red to
// 3 alpha. The tables start as GXInit fills them. A table or a channel past 3 is ignored.
void preburst_draw_swap_table(int32_t table, int32_t red, int32_t green, int32_t blue, int32_t alpha);
// GXSetTevSwapMode's for stage 0, the screen draws' one stage: the tables its rasterized colour and its texture read
// through, 0 to 3; GX_TEV_SWAP0 for both until the game sets others. The draws carry the two tables' swaps (sonarlib's
// kits/ninja/screen.h, sl_ninja_screen_state's swapped). A table past 3 is ignored.
void preburst_draw_swap_mode(int32_t ras_table, int32_t texture_table);
// The anchor of the game's 2D drawn until the next call, for a display wider than the console's frame: an sl_anchor,
// 0 for the middle, the kit's own. The overrides of what the game draws at an edge set it around their draws and 0
// after. It ends a window's tie (preburst_draw_anchor_window).
void preburst_draw_anchor(int32_t anchor);
// Sets the anchor nearest a rectangle placed at position, of size, on the console's 640 x 480 frame
// (sl_anchor_of_rect), the radar's box: what is drawn in a corner keeps to the display's corner. Until the next
// preburst_draw_anchor, the views of the 3D drawn meanwhile are tied to the rectangle (seam/view.c, sonarlib's
// sl_view_tie_to_rect), so a radar's map is placed and scaled with its box.
void preburst_draw_anchor_window(const float position[2], const float size[2]);
// For a window that gives no rectangle, a callback's that draws where its callback places it: its draws until the next
// preburst_draw_anchor are anchored by the first one's rectangle on the frame, as preburst_draw_anchor_window anchors
// that rectangle, at ui_scale, 0 for the display's rule (the scale sonarlib's sl_panel_layout gives such a window);
// until that draw, centered.
void preburst_draw_anchor_by_first_draw(uint32_t ui_scale);
// 1 while the windows of a root draw (preburst_windows_render), each at its place; 0 after. What the windows' layer
// (preburst_windows_layer) draws outside the windows is placed by the blocks laid out meanwhile.
void preburst_draw_windows(int32_t on);
// What the game draws until the next call is, for a display wider than the console's frame: an sl_ninja_screen_kind
// (sonarlib's kits/ninja/screen.h), 0 for the game's 2D, the kit's automatic kind. PREBURST_KIND_EDGES for the game's
// 2D whose content reaches the frame's left or right edge, a rule or a bar with no artwork, which then reaches the
// display's; PREBURST_KIND_OVER_SCENE for what is drawn over the 3D at the places the game projected it, the effects
// the game draws in its 2D: the particles' sprites, glares, lens flares. The overrides of the functions that draw them
// set it around their draws and 0 after, or the kind it returns, the one it replaces, where the draw may run inside
// another's mark. PREBURST_KIND_BACKDROP and the kinds after it for what the game draws behind the rest to fill the
// frame, a menu's or a loading screen's art, its logos' plates, the patterns and effects over them: kept at the
// frame's height in the display's middle, not at the UI scale, and on a wider display filled to its sides, by the
// kind, from what the game draws (sonarlib's SL_NINJA_SCREEN_BACKDROP): PREBURST_KIND_BACKDROP_REPEATED for art that
// repeats at the frame's width, PREBURST_KIND_BACKDROP_MIRRORED for art that does not repeat,
// PREBURST_KIND_BACKDROP_HELD for a plate whose edges' colour fills the sides, and PREBURST_KIND_BACKDROP for what
// fills none, as an effect kept on its art, or what the override draws across the columns itself
// (preburst_draw_backdrop_columns).
int32_t preburst_draw_kind(int32_t kind);
// The frame's columns, from first to last, that a backdrop shows on the display (PREBURST_KIND_BACKDROP): 0 to 640 at
// the console's shape and with sonar.video.widescreen off, and wider on a wider display, 320 less and more 320 times
// the display's widening (sonarlib's sl_render_get_widening). For an override whose art repeats at a period of its own,
// which draws it again across them.
void preburst_draw_backdrop_columns(float columns[2]);
// The UI scale in percent the game's 2D in the display's middle is drawn at: sonar.video.ui_scale, at most 100
// (sonarlib's sl_anchor_ui_scale for SL_ANCHOR_CENTER), and 100 before the first present and on the null sink. For an
// override that covers what a smaller scale shows of a draw past the frame's edges.
uint32_t preburst_draw_middle_ui_scale(void);
// 1 while the game draws a list it rebuilds each tick in an order of its own, the particles' sprites, whose quad k need
// not be the last tick's quad k: their runs take no id, so with sonar.video.smooth_motion on the presenter blends none
// of them with the last tick's and they show as the tick drew them (sonarlib's kits/ninja/screen.h,
// sl_ninja_screen_state's unordered); 0 after. The overrides that draw the particle tree set it around it.
void preburst_draw_unordered(int32_t on);
// The view matrix, world to eye, by which the game placed what it draws until the next call over the scene
// (PREBURST_KIND_OVER_SCENE), when it projected the draws' points from the world through the matrix it draws by
// (current_matrix), as a particle's sprite that is not in the screen's space: the kit records them in that camera's
// world, so at a present between two ticks they move with the scene's blended camera and stay where the world shows
// them (sonarlib's kits/ninja/screen.h, sl_ninja_screen_state's scene_view). NULL after, and for a draw the game placed
// on the screen. The overrides that draw the particles' sprites set it for each sprite.
void preburst_draw_scene_view(const float (*view)[4]);
// A point of the scene the game projected to the frame (project_world_to_screen): x and y in the viewport's pixels, and
// whether it lies before the eye (in_front; an orthographic projection's always does). What the object that projected
// it draws next of the game's 2D in its render, centered, tied to no window and of the automatic kind, as a speech
// balloon at its speaker's head, an item's name, a damage number or a grave's name over its place, is the game's UI at
// that point of the scene (sonarlib's kits/ninja/screen.h, SL_NINJA_SCREEN_IN_SCENE): it lands where the widened scene
// shows the point and is scaled at the display's UI scale about it, so it keeps to the scene on any display and UI
// scale. Each object's draws in a frame are scaled about one point, the nearest to the projected point of the
// rectangle its draws took in the frame before (the projected point itself in its first frame), so a balloon the game
// moves to a slot away from its far speaker shrinks toward the speaker and stays whole. Only renders count a point.
void preburst_draw_scene_point(const float point[2], int32_t in_front);
// Draws the windows of root, a viewport's window root (get_viewport_window_root), as TObject::render_nodes draws them,
// each at the place sonarlib's sl_panel_layout gives it (seam/windows.cpp), in the play session (is_game_scene_phase):
// the HUD, the silent windows, at the display's UI scale, which never moves it when a menu opens; the in-game menus at
// a scale of their own, never under the game's own 100 nor over 150, and clear of each other, the HUD and the
// display's edges. At UI scale 100 both draw at one scale, joined as on the console. In any other phase, as the
// character maker's, centered as the game draws them. TWindowCtrlScreen's render calls it.
void preburst_windows_render(void* root);
// Draws the windows of a specific viewport's window root (0..3), placing them inside that viewport's split-screen
// tile when split screen is active and tracking each viewport's shown windows and layout independently.
void preburst_windows_render_viewport(int32_t viewport_index, void* root);
// Draws the in-game menu's backdrop of a viewport (draw_menu_backdrop_gradients), the strips around the scene the menu
// moves to its side, stretched across the display, with its inner edges where the menu's windows beside them stand at
// the menu's scale (seam/windows.cpp): the left edge at the game's left times that scale over 100 from the display's
// left edge, the bottom edge at the game's distance from the frame's bottom times that scale. The game's edges in any
// other phase than the play session's. TWindowCtrlScreen's render calls it.
void preburst_windows_backdrop(int32_t viewport_index);
// 1 while the game draws its window layer, the windows and what it draws for them, 0 after: TMainTask's render_ui marks
// it. What an object of the layer draws outside the windows (preburst_windows_render) of the game's 2D, centered and
// tied to no window, as a palette button's press flash, which the game places from the palette's place on the
// console's frame, takes the anchor of the block of windows its first such draw lands in, so on a display of another
// shape it stays on the element it belongs to, at the element's UI scale; one that lands in none stays centered.
void preburst_windows_layer(int32_t on);
// 1 while the in-game menu has moved the scene to its side, its view rectangle set in the play session
// (seam/windows.cpp): the scene's view stretches as the menu's backdrop does (seam/view.c), with shift, in clip x and y
// over w before the stretched view's widening, added to its projection, so its middle is the middle of the frame the
// backdrop's edges leave (preburst_windows_backdrop); 0, with shift untouched, for every other scene, the character
// maker's among them.
int32_t preburst_windows_scene_moved(float shift[2]);
// 1 when the in-game menu's column joins the player's status above it into one frame, as on the console
// (TWindowMenuMainMenu::is_not_split_screen's override): at sonar.video.ui_scale 100, where the menu and the HUD are
// drawn at one scale, and outside the play session. At any other UI scale the menu is sized apart from the HUD
// (seam/windows.cpp), so its column stands alone in its own frame, as in a split screen's tile.
int32_t preburst_windows_menu_joins_hud(void);

// The marks' values for the overrides, which include none of sonarlib's headers: sonarlib's sl_anchor
// (sonar/render/frame.h) and sl_ninja_screen_kind, which seam/screen.c checks them against.
enum {
    PREBURST_ANCHOR_LEFT = 1,             // SL_ANCHOR_LEFT, against the display's left edge
    PREBURST_ANCHOR_RIGHT = 2,            // SL_ANCHOR_RIGHT, against the display's right edge
    PREBURST_ANCHOR_STRETCH = 3,          // SL_ANCHOR_STRETCH, stretched across the display
    PREBURST_ANCHOR_BOTTOM = 0x20,        // SL_ANCHOR_BOTTOM, a row: the UI scale holds the frame's bottom row
    PREBURST_KIND_OVER_SCENE = 1,         // SL_NINJA_SCREEN_OVER_SCENE
    PREBURST_KIND_EDGES = 2,              // SL_NINJA_SCREEN_EDGES
    PREBURST_KIND_BACKDROP = 4,           // SL_NINJA_SCREEN_BACKDROP
    PREBURST_KIND_BACKDROP_REPEATED = 5,  // SL_NINJA_SCREEN_BACKDROP_REPEATED
    PREBURST_KIND_BACKDROP_MIRRORED = 6,  // SL_NINJA_SCREEN_BACKDROP_MIRRORED
    PREBURST_KIND_BACKDROP_HELD = 7,      // SL_NINJA_SCREEN_BACKDROP_HELD
    PREBURST_KIND_BACKDROP_FEATHERED = 8, // SL_NINJA_SCREEN_BACKDROP_FEATHERED
    PREBURST_KIND_BACKDROP_BLENDED = 9    // SL_NINJA_SCREEN_BACKDROP_BLENDED
};

// --- The textures (seam/texture.c) --------------------------------------------------------------------------------

// The most texture maps GX has, and the most palette names the game's TLUT region callback gives regions to
// (render/gjSystem.c's init_gx_display).
#define PREBURST_TEXTURE_MAPS 8
#define PREBURST_TLUT_NAMES 0x50

// Binds texels to a texture map, as GXInitTexObj or GXInitTexObjCI and GXLoadTexObj bind them: a GX format, its size,
// the wraps across s and t, whether the levels after the first follow it, down to 1 x 1, and for a CI format the
// palette name it reads (any other gives -1). The sampling is GXInitTexObj's: linear, between levels when mipmapped,
// until preburst_draw_texture_lod sets another. A map past the last is ignored.
void preburst_draw_texture(int32_t map, const void* texels, uint32_t width, uint32_t height, int32_t format,
                           int32_t wrap_s, int32_t wrap_t, int32_t mipmap, int32_t tlut);
// Sets the sampling of the texture last bound to the map, as GXInitTexObjLOD sets it before GXLoadTexObj: the minifying
// and magnifying filters, the LOD range and its bias.
void preburst_draw_texture_lod(int32_t map, int32_t min_filter, int32_t mag_filter, float min_lod, float max_lod,
                               float lod_bias);
// Loads a palette to a name, as GXInitTlutObj and GXLoadTlut load it: its GX format and its count entries, copied, as
// TMEM holds them, in the console's byte order. A name past the last is ignored.
void preburst_draw_tlut(uint32_t name, int32_t format, uint32_t count, const void* entries);
// The game wrote or freed size bytes at texels: a texture made from any of them is made again when next drawn. Each
// override of a function that writes or frees texels the game has drawn with calls it.
void preburst_draw_texels_changed(const void* texels, uint32_t size);
// The game updated a dynamic texture's texels in place (such as a menu font glyph page or indirect warp buffer): kept
// in a persistent SL_TEXTURE_DYNAMIC texture and uploaded at most once per frame before submit, avoiding per-write GPU
// texture creation and broken 2D draw batches.
void preburst_draw_texels_dynamic(const void* texels, uint32_t size);
// The game loaded a texture's texels: a GX format, its size, and whether the levels after the first follow it, down to
// 1 x 1. Its texture is made now, under the load, as its draws will make it, and kept until the texels change
// (preburst_draw_texels_changed), so that no draw decodes it. A CI texture, whose palette is the one bound at its draw,
// is made at its draw.
void preburst_texture_loaded(const void* texels, uint32_t width, uint32_t height, int32_t format, int32_t mipmap);
// Direct VRAM-resident static texture upload (on memory-constrained consoles, non-CI GVM textures upload straight into
// GPU VRAM without keeping a permanent raw pixel duplicate in Main RAM).
void preburst_texture_direct_upload(int32_t enable);
int32_t preburst_texture_is_direct_upload(void);
void preburst_texture_loaded_direct(const void* token, const void* src_texels, uint32_t width, uint32_t height,
                                    int32_t format, int32_t mipmap);

// --- The screen's draws (seam/screen.c) ---------------------------------------------------------------------------

// A vertex as the game hands it to GX: position, RGBA8 color, texture coordinate.
typedef struct preburst_screen_vertex {
    float position[3];
    uint8_t color[4];
    float uv[2];
} preburst_screen_vertex;

// Sets a vertex's color from the game's RGBA word, red in its top byte, by value.
static inline void preburst_screen_color(preburst_screen_vertex* vertex, uint32_t rgba) {
    vertex->color[0] = (uint8_t)(rgba >> 24);
    vertex->color[1] = (uint8_t)(rgba >> 16);
    vertex->color[2] = (uint8_t)(rgba >> 8);
    vertex->color[3] = (uint8_t)rgba;
}

// Sets a vertex: its position, the game's RGBA word and its texture coordinate.
static inline void preburst_screen_put(preburst_screen_vertex* vertex, float x, float y, float z, uint32_t rgba,
                                       float s, float t) {
    vertex->position[0] = x;
    vertex->position[1] = y;
    vertex->position[2] = z;
    preburst_screen_color(vertex, rgba);
    vertex->uv[0] = s;
    vertex->uv[1] = t;
}

// Begins a draw of count vertices of a GX primitive (GX_QUADS to GX_LINESTRIP) in the draws' state: returns the count
// vertices, zeroed, for the caller to fill before preburst_screen_end, as the vertices after GXBegin. The draw goes to
// the open frame, or with none open, as after a copy, to the next, which it begins (preburst_frame_begin), as GX's goes
// to the EFB the copy cleared. NULL for a count of 0, which draws nothing, as GX draws nothing, and while the draw
// distance mutes the draws (preburst_distance_muted); NULL, with the draw counted as dropped, when the render module
// gives no frame, the primitive is not one of these, the count is past 65535, or memory runs out.
preburst_screen_vertex* preburst_screen_begin(int32_t primitive, uint32_t count);
// Draws the vertices preburst_screen_begin returned, on sonarlib's Ninja kit (kits/ninja/screen.h). Nothing happens
// after a begin that returned NULL.
void preburst_screen_end(void);

// The screen's counts since the start, for the port's report.
typedef struct preburst_screen_counts {
    uint64_t draws;      // draws the kit took
    uint64_t text;       // of them, the font's glyphs (preburst_draw_text)
    uint64_t left;       // of them, anchored against the display's left edge (preburst_draw_anchor)
    uint64_t right;      // of them, anchored against its right edge
    uint64_t edges;      // of them, the game's 2D whose content reaches the frame's edges (preburst_draw_kind)
    uint64_t over;       // of them, drawn over the scene (preburst_draw_kind)
    uint64_t in_scene;   // of them, the game's UI at a point of the scene (preburst_draw_scene_point)
    uint64_t backdrops;  // of them, a backdrop's (preburst_draw_kind)
    uint64_t dropped;    // draws that reached no frame: none given, a primitive or count GX does not take, or no memory
    uint64_t refused;    // runs core refused
    uint64_t runs;       // runs the kit recorded
    uint64_t views;      // views the kit recorded
    uint64_t untextured; // textured draws whose texels made no texture, drawn with the vertex color alone
    uint64_t stale;      // binds whose texels changed while their hash was kept, when checked (preburst_texture_check)
} preburst_screen_counts;
void preburst_screen_get_counts(preburst_screen_counts* out);
// With on, every texture drawn has its texels hashed again and compared with the hash kept for them; a mismatch counts
// as stale. A test's check that every write of the texels reaches preburst_draw_texels_changed.
void preburst_texture_check(int32_t on);

// --- The game's objects (seam/objects.cpp) -----------------------------------------------------------------------

// The owners of the draws' ids: the game's objects (TObject). The game's walks of its objects' draws mark each
// object's render() and render_shadows() by a begin and an end (override/TObject_render_nodes.cpp,
// TObject_render_deferred_nodes.cpp, TObject_render_shadows_for_each_node.cpp), and every draw on the kits between them
// takes an id of the innermost object open, the key of what it draws (a model's binding, a strip's family and
// vertices) and a count of that pair's draws in the frame's pass, the shadow pass's and each split screen tile's apart
// from the scene's (seam/chunk.cpp, seam/strip.cpp), core's keyed owners (sl_owner_begin_keyed, sl_owner_id). A draw so
// pairs with the same object's draw of the last frame whatever else the frame drew before it, as the presenter blends
// it (docs/architecture.md, The draws' ids). An object is its place, its offset in the console's memory (or in the
// program's data, for one the program holds), retired when it ends (preburst_object_gone, from TObject's destructor;
// sl_owner_retire), so an object made where another ended never pairs with it. A draw outside every object has its
// key's id, with a count of that key's draws in the frame's pass. The game's thread.

// Opens the draws of `object`, over any open: the draws until its end are its own, in this frame and the next if a
// copy ends the frame before it ends.
void preburst_object_begin(const void* object);
// Opens the draws of a sub-part `part` of `object` (e.g. an indexed static or animated entry of a map section, or a
// queued indirect effect keyed by its stable world placement), in a namespace disjoint from plain objects so repeated
// draws of shared models under one container object never collide when sibling parts are culled or reordered.
void preburst_object_begin_part(const void* object, uint64_t part);
// Ends the draws of the object last opened.
void preburst_object_end(void);
// `object` ends: an object later made at its place is another.
void preburst_object_gone(const void* object);

// --- The game's 3D strips (seam/strip.cpp) -----------------------------------------------------------------------

// The 3D the game writes with GXBegin each frame (step 17i): its particle strips (emit_particle_strip_vertices), trails
// (draw_untextured_trail_strip), lines (draw_line_list) and fans (draw_tri_fan_3d), all in the camera's space that
// load_camera_view_matrix loads (preburst_draw_position_matrix). Each override keeps the game's arithmetic, writes the
// vertices it handed GX into the buffer preburst_strip_begin returns and draws them by preburst_strip_end: one frame
// mesh a draw, in the scene's view (preburst_view_draw), in the draws' state, with map 0's texture when textured, on
// sonarlib's Ninja kit (sl_ninja_screen_draw_world, through seam/screen.c), and a line of a width as quads that wide.
// The mesh's id is the game's object that draws it (The game's objects, above) with its family and its vertices'
// place, and a count of that key's draws in the object, the same in every run: the vertices' place is their offset in
// the console's memory when they lie there (preburst_heap_owns) and 0 when they do not; so the presenter blends each
// strip with the same strip of the same object in the last frame. The game's fog, which these draws are
// drawn under on the console (apply_scene_fog's GXSetFog, middleware/ginja/src/SceneFog.c:60), is not drawn yet: step
// 17f's lighting seam will give it. The game's thread.

// The families, one a vertex layout the game writes.
enum {
    PREBURST_STRIP_PARTICLE = 0, // position, color, texture coordinate: emit_particle_strip_vertices
    PREBURST_STRIP_TRAIL = 1,    // position, color: draw_untextured_trail_strip
    PREBURST_STRIP_LINE = 2,     // position, color, a line width: draw_line_list
    PREBURST_STRIP_FAN = 3       // position, color, a texture coordinate when textured: draw_tri_fan_3d
};

// Begins a draw of count vertices of a GX primitive (GX_QUADS to GX_LINESTRIP) of a family, for `object` (the vertices
// the game wrote), with GXSetLineWidth's width in sixths of a pixel for lines (0 draws lines one pixel wide): returns
// the count vertices, zeroed, for the override to fill before preburst_strip_end, as the vertices after GXBegin. NULL
// for a count of 0, which draws nothing, as GX draws nothing, and while the draw distance mutes the draws
// (preburst_distance_muted); NULL, counted as dropped, for a family, primitive or count past 65535 it does not take,
// or no memory.
preburst_screen_vertex* preburst_strip_begin(int32_t family, const void* object, int32_t gx_primitive, uint32_t count,
                                             uint32_t line_width);
// Draws the vertices preburst_strip_begin returned. Nothing happens after a begin that returned NULL.
void preburst_strip_end(void);

// The strips' counts since the start, for the port's report.
typedef struct preburst_strip_counts {
    uint64_t particle;   // particle strips drawn
    uint64_t trail;      // trails drawn
    uint64_t line;       // line lists drawn
    uint64_t fan;        // fans drawn
    uint64_t tev;        // of them, draws through TEV past the state's one stage (preburst_draw_tev_counts)
    uint64_t dropped;    // draws that reached no frame or view, or that preburst_strip_begin did not take
    uint64_t refused;    // draws core refused
    uint64_t untextured; // textured draws whose texels made no texture, drawn with the vertex color alone
} preburst_strip_counts;
void preburst_strip_get_counts(preburst_strip_counts* out);

// --- The scene's view (seam/view.c) -------------------------------------------------------------------------------

// The game's 3D as views of its own, in the frame before the 2D drawn after it (step 17a). The view's state is the
// draws' projection, viewport, scissor and scissor offset (preburst_draw_*), the camera and the split screen's tile. At
// the first 3D draw after the state changed (preburst_view_draw, preburst_draws_left), the frame takes a view of it:
// the camera's view; GX's projection as core's (sl_gx_projection_to_core); the viewport and scissor with the scissor
// offset taken off, so the view's rectangle carries a tile and core is handed no offset; anchored by
// sl_view_default_anchor for the whole screen, so a full-width perspective view is SL_ANCHOR_STRETCH, which widescreen
// widens (Hor+) and which shows as SL_ANCHOR_CENTER at 4:3 with widescreen off; SL_ANCHOR_STRETCH for a tile, and for a
// perspective view of the frame's size whose scissor holds it while the in-game menu has moved it to its side
// (preburst_windows_scene_moved), its projection moved with the backdrop's edges; a view drawn while a window's or the
// radar's rectangle is marked (preburst_draw_anchor_window) tied to it (sl_view_tie_to_rect), one of the game's 2D at
// the rectangle's anchor. A change with no 3D draw after it makes no view. Each view's id is its kind's count in the
// frame (sl_view_ids): the clear, the scene and each tile are kinds of their own, and the views tied to the game's 2D
// are counted apart from the screen's and the scene's, so a tied view's anchor never shifts a scene view's id. A frame
// begun in another phase of the main loop than the last (preburst_phase_current) is a cut: nothing in it blends
// (sl_frame_snap_all), and core's SL_SNAP_AUTO_CUT finds the cuts within a phase.

// The camera's view the game made in set_camera_look_at, C_MTXLookAt's: world to view, GX's Mtx. The game's thread.
void preburst_view_camera(const float view[3][4]);
// The split screen's tile set_split_viewport sets: view `view`, from 0, of `views`; one view or fewer is the whole
// screen, as set_fullscreen_viewport sets it. The game's thread.
void preburst_view_tile(int32_t views, int32_t view);
// Marks a pre-scene render subpass (1: TObject::render_shadows_for_each_node, as TFloorReflection's mirrored pass;
// 2: TLiveCameraView's monitor render), returning the previous subpass: isolates its view IDs and per-object draw
// ordinals from the main player scene and attaches scene lights to the main scene (0). The game's thread.
int32_t preburst_view_subpass(int32_t kind);
// The game's shadow pass begins (begin_shadow_map_pass), after its viewport, scissor and projection are set, with its
// light's view, world to eye, as the pass made it current: the 3D drawn until its end is drawn in views of the light,
// marked SL_VIEW_SHADOW_MAP and laid out against the frame (SL_ANCHOR_CENTER), after a view that clears the shadow
// map's 256 x 256 square at the frame's top left to the copy's clear (GXSetCopyClear's, alpha and all). The game's
// thread.
void preburst_view_shadow_begin(const float light_view[3][4]);
// The game's shadow pass ends (end_shadow_map_pass) with its copy, GXCopyTex's: the width x height pixels at the
// frame's top left, as GX's intensity of red and alpha in 4 bits each (GX_TF_IA4's copy), to the shadow map's texels
// at texels, of the GX texture format `format`, which draws then sample from core's copy target
// (preburst_texture_copy_target). The copy clears what it copied to the copy's clear, opaque. Nothing happens without
// a pass begun. The game's thread.
void preburst_view_shadow_end(const void* texels, uint32_t width, uint32_t height, uint32_t format);
// A copy of the scene (capture_viewport_texture, the floor reflection's, the live camera's and the snapshot's),
// GXCopyTex's of the rectangle GXSetTexCopySrc sets: the width x height pixels at left, top of the frame as the 3D
// drawn so far left them, in GX's RGB565, to the texels at texels of the GX texture format `format`, which draws then
// sample from core's copy target (preburst_texture_copy_target). The 3D drawn after it goes in a view after the one it
// copies; core's scene holds no 2D, which it draws over the scene at the present. The copy is recorded at the first
// draw in the frame that reads the texels, so a frame that reads none copies nothing; with clear, GXCopyTex's clear,
// at once, the copied rectangle's color and depth cleared to the copy's clear (GXSetCopyClear's), opaque. Nothing
// happens in the shadow pass. The game's thread.
void preburst_view_capture(const void* texels, uint32_t left, uint32_t top, uint32_t width, uint32_t height,
                           uint32_t format, int32_t clear);
// A whole-frame scene capture widened across the display's columns outside split screen (capture_viewport_texture and
// the floor reflection's copy), with the projected aspect and shifted screen offset that match its columns.
void preburst_view_capture_wide(const void* texels, uint32_t width, uint32_t height, uint32_t format, int32_t clear);
float preburst_view_capture_aspect(float aspect);
void preburst_view_capture_offset(float* x, float* y);

// The scene's counts since the start, for the port's report.
typedef struct preburst_view_counts {
    uint64_t scenes;         // scene views the frames took
    uint64_t after_screen;   // of them, those opened after a screen draw in their frame: 3D drawn after 2D
    uint64_t tiles;          // of them, a split screen's tiles
    uint64_t refused;        // scene views core refused
    uint64_t cuts;           // frames that blend nothing, begun in a new phase
    uint64_t shadow_passes;  // the game's shadow passes (preburst_view_shadow_begin)
    uint64_t shadow_copies;  // their copies to the shadow map that core took
    uint64_t captures;       // the game's captures of the scene (preburst_view_capture)
    uint64_t capture_copies; // their copies that core took, those a draw read
} preburst_view_counts;
void preburst_view_get_counts(preburst_view_counts* out);

// --- The heap (seam/heap.c) ---------------------------------------------------------------------------------------

// Whether a new block comes from the host's heap rather than the game's: inside sonarlib's host scope, on a thread
// that is not one of the game's, or while `game_heap` is NULL, before the game's heap exists. Any thread.
int preburst_heap_is_host(const void* game_heap);
// Whether `block` lies in the console's main memory, where the game's heap is, so it goes back to the game's heap.
// 0 for NULL and with no main memory. Any thread.
int preburst_heap_owns(const void* block);

// The game's pools (THeap) count the console's bytes (docs/architecture.md, The pools count the console's bytes): a
// pool's arena holds PREBURST_POOL_SCALE of the host's bytes for each of the console's, the pointer's size over the
// console's 4, and a node's offset, size and header are the console's, PREBURST_POOL_NODE bytes, laid at the host's
// address of that offset (override/THeap_THeap.cpp, THeap_heap_alloc.cpp and THeap_heap_free.cpp). A block's size is
// the console's that the layout pass says before each allocation of a record the host sizes otherwise (sonarlib's
// sl_mem_console_size), so a pool takes the blocks the console's took and refuses those it refused. The host's header,
// a pointer and a size_t, is the console's 8 bytes scaled, and its record fits a node when it is at most
// PREBURST_POOL_SCALE times the console's, as each record a host of 64 bits lays out is; sonarlib counts a larger one
// at the fewest bytes whose node holds it and logs and counts it (sl_mem_console_size_overruns).
#define PREBURST_POOL_NODE 8u
#define PREBURST_POOL_SCALE (sizeof(void*) / 4u)

// The marks of the game's pools (THeap) for AddressSanitizer (seam/pool_marks.c), in a sanitized build only (./preburst
// sanitize; docs/architecture.md, The pools under AddressSanitizer). A pool carves its blocks out of one block of the
// system heap, which the sanitizer takes for one allocation, so THeap's two overrides (override/THeap_heap_alloc.cpp
// and override/THeap_heap_free.cpp) poison what no live block owns: the pool's header, each block's header, the free
// nodes, and the bytes of a block past the size asked for, to its node's end. The nodes, their addresses and their
// sizes are those of any build. PREBURST_POOL_HEADERS is on the two functions, which read and write the headers and
// are not instrumented. Without the sanitizer PREBURST_POOL_MARKS is not defined, the functions below do not exist
// and PREBURST_POOL_HEADERS is nothing. The game's thread.
#if defined(__SANITIZE_ADDRESS__)
#define PREBURST_POOL_MARKS 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define PREBURST_POOL_MARKS 1
#endif
#endif
#ifdef PREBURST_POOL_MARKS
#define PREBURST_POOL_HEADERS __attribute__((no_sanitize("address")))
// Poisons the size bytes at `at`, and makes them addressable again. A size of 0 does nothing.
void preburst_pool_poison(const void* at, uintptr_t size);
void preburst_pool_unpoison(const void* at, uintptr_t size);
// Whether the byte at `at` is poisoned.
int preburst_pool_is_poisoned(const void* at);
// A free of `block` that is no live block of `pool`: free already, or no block's start. Counts it, prints the pool
// and the block, and makes the sanitizer report a read of a poisoned byte of the seam's own, so the report's stack
// names who freed it (a use-after-poison at seam/pool_marks.c). THeap::heap_free then goes on as in any build.
void preburst_pool_bad_free(const void* pool, const void* block);
// The bad frees so far.
uint32_t preburst_pool_bad_frees(void);
// Whether a bad free makes its report, as it does from the start, or is only counted: tests/game_heap.cpp's, whose
// bad frees are meant.
void preburst_pool_report_bad_frees(int report);
// Poisons the gaps of a relocatable file: the runs of its data the importer found its root not to reach, which the
// host's file holds as a fill and lists in a table its trailer names (a scene's models that no section's object
// names; importer/relocs.cpp, docs/architecture.md, The scenes' gaps). `data` is the file as read, trailer and all,
// of `size` bytes; apply_rel_relocations calls it once the file is relocated (override/apply_rel_relocations.cpp),
// so a read of a gap is the sanitizer's report, where any other build reads the fill. A file that lists none is left
// as it is. The sanitizer marks whole words of 8 bytes, so up to the last 7 bytes of a gap that ends inside a word
// stay readable. The marks go when the game frees the file's block (THeap's overrides above mark each block anew).
// Returns the gaps poisoned.
uint32_t preburst_rel_gaps_poison(const void* data, uintptr_t size);
#else
#define PREBURST_POOL_HEADERS
#endif

// --- The models (seam/models.cpp) ---------------------------------------------------------------------------------

// The compiled models bound to the addresses the game loads them at (step 17c; docs/architecture.md, The models). Each
// of the game's relocators calls preburst_models_load with its file's bytes before the base is added. The seam hashes
// them once, as the importer hashed the unit it laid out (sl_hash_xxh3, seed 0), and opens the package's entry of the
// hash, game:preburst/models/<hash> (importer/model_store.hpp). It reads the entry's models once and keeps them by the
// hash, so the same bytes loaded again find them read. Then it binds each tree's root and each node's model address,
// at the bytes' address, on the Ninja kit's table (sl_ninja_bindings). Bytes loaded over a block loaded before unbind
// that block first. The game's heap gives every block back through free_to_sys_heap, which calls preburst_models_free,
// and everything bound inside the block is unbound. The chunk draws' seam (seam/chunk.cpp) finds each tree's binding
// by its root, and counts each model of a tree nothing bound through preburst_models_unbound, and so do the Ginja
// draws' (The Ginja draws). The run's line prints the count as "unbound". Loads, frees and draws are the game's code,
// on its threads, one at a time.

// The relocators, as the counts name them.
enum {
    PREBURST_RELOCATOR_CHUNK = 0,      // read_ninja_chunk: a chunk's body, by its POF0 (the BML archives' among them)
    PREBURST_RELOCATOR_RESOURCE = 1,   // load_nj_chunk_model_resource: the same, into a block of its own
    PREBURST_RELOCATOR_REL = 2,        // apply_rel_relocations: a relocatable file, by its table
    PREBURST_RELOCATOR_POINTERS = 3,   // apply_pointer_relocations: a text file, by the table beside it
    PREBURST_RELOCATOR_DATA_BLOCK = 4, // relocate_data_block_pointers: the character maker's shapes, by their table
    PREBURST_RELOCATORS = 5
};

// The bytes a relocator is about to relocate at data, of size bytes, before the base is added; name is the file's
// name where the relocator has one, else NULL. Hashes them, reads their entry's models once, and binds them at data.
void preburst_models_load(int32_t relocator, const void* data, uint32_t size, const char* name);
// The game's heap is about to free a block at block of size bytes: everything bound inside it is unbound.
void preburst_models_free(const void* block, uint32_t size);
// A draw of the model at model (a chunk model's, or a Ginja model's with ginja), counted as unbound when nothing binds
// a node's model there (sl_ninja_bindings_model_count).
void preburst_models_drawn(const void* model, int32_t ginja);
// A draw of the model at model that nothing bound, counted, and listed for the report with the block it lies in.
void preburst_models_unbound(const void* model, int32_t ginja);
// The game's writes to a bound model's bytes, kept as values in their place (step 17g): each override of a function
// that writes a model's draw data calls one of these instead of writing, and every draw of a tree with the model
// takes the values (sl_ninja_uv_offset, sl_ninja_texture_write): the kit moves the texture coordinates by a texture
// transform and binds the texture and the wraps written. No model byte is read for it, and a load or free over the
// model forgets its values. The game's thread.
//
// scroll_chunk_plist_uvs added ds and dt to the texture coordinates of the strips that follow the texture chunks of
// index texture in the polygon list at plist, and cleared those chunks' clamps: the steps are summed, as the
// console's 16-bit coordinates sum them, for each bound model whose list it is, found once among the models bound in
// the block the list lies in. A list no bound model has is counted (preburst_models_counts.unresolved_writes).
void preburst_models_plist_scrolled(const void* plist, int32_t ds, int32_t dt, uint32_t texture);
// The game's code stored the console's bytes of value at at, in a chunk model's polygon list, as the console's stb, sth
// and stw store them, the high byte first: each bound model whose list holds them keeps them as values, by their
// offset from the list's start, and its draws take them (sl_ninja_list_write): a material's colour, a chunk's blend
// bits, a strip's flags, a texture chunk's clamps. A byte stored as the model's own is not kept. The list is found
// among the models bound in the block it lies in, each block's lists once, at its first store, or for a list in no
// block among the tests' trees and the game's code's. A store in no bound model's list is dropped and counted
// (preburst_models_counts.unresolved_list_bytes).
void preburst_models_store8(const void* at, uint8_t value);
void preburst_models_store16(const void* at, uint16_t value);
void preburst_models_store32(const void* at, uint32_t value);
// The console's bytes at at, as the console's lbz, lhz and lwz load them: the polygon list's as the game last stored
// them, else the model's own. A load in no bound model's list is the host's bytes there read as the console's list
// (sl_ninja_chunk_list_to_host), and counted (unresolved_list_bytes).
uint8_t preburst_models_load8(const void* at);
uint16_t preburst_models_load16(const void* at);
uint32_t preburst_models_load32(const void* at);
// scroll_ginja_mesh_uvs added du and dv to the texture coordinates of the Ginja model at model, and set the wraps of
// the first record's texture parameters to repeat in the lists of repeat_lists (bit 0 the primary, bit 1 the
// secondary; 0 without its rewrite).
void preburst_models_ginja_scrolled(const void* model, int32_t du, int32_t dv, uint32_t repeat_lists);
// set_ginja_model_texture_slot set the texture index of the first record's texture parameters to slot in the lists
// of lists (bit 0 the primary, bit 1 the secondary) of the Ginja model at model.
void preburst_models_ginja_slot(const void* model, uint32_t lists, uint32_t slot);
// A UvScrollBuffer's constructor collected the Ginja model at model for the buffer at buffer
// (collect_scroll_uv_entries): it set the wraps of the first record's texture parameters to repeat in the lists of
// lists (bit 0 the primary, bit 1 the secondary), and took a copy of the texture coordinates of its arrays, `arrays`
// of them, which the buffer's offsets set again. first is nonzero while the constructor has taken no array yet: the
// buffer's list begins again. The seam keeps each model with the steps its coordinates had summed then, the copy's.
void preburst_models_buffer_collected(const void* buffer, const void* model, uint32_t lists, uint32_t arrays,
                                      int32_t first);
// UvScrollBuffer::apply_uv_offset set every collected array of the buffer at buffer to its copy plus ds and dt: each
// model the buffer collected takes the steps it had summed at the collect plus ds and dt, wrapped as the console's
// 16-bit coordinates wrap.
void preburst_models_buffer_offset(const void* buffer, int32_t ds, int32_t dt);
// A StripBufferPair's constructor collected the strips of the polygon list at plist for the pair at pair
// (collect_plist_strips_by_texture): the type 0x41 strips that follow a texture chunk of index texture, matched set
// as the walk found it at the list's start, `taken` of them, with a copy of their texture coordinates, which the
// pair's scrolls set again. first is nonzero while the constructor has taken no strip yet: the pair's list begins
// again. Each bound model whose list it is is kept with the steps its coordinates of that texture had summed then,
// the copy's, when the strips are those a uv offset moves (sl_ninja_uv_offset): each right after a type 8 texture
// chunk, of type 0x41 and no user words, and no other strip after one of that index. A list whose strips are not
// those is logged, counted (preburst_models_counts.pair_unfollowed) and drawn unmoved.
void preburst_models_strips_collected(const void* pair, const void* plist, uint32_t texture, int32_t matched,
                                      uint32_t taken, int32_t first);
// StripBufferPair::scroll_uvs set every collected strip of the pair at pair to its copy plus ds and dt: each model
// the pair collected takes the steps it had summed at the collect plus ds and dt, wrapped as the console's 16-bit
// coordinates wrap.
void preburst_models_strips_offset(const void* pair, int32_t ds, int32_t dt);
// The values a drawing run of the draw distance writes (preburst_distance_render), which the run's draws take as they
// are recorded. A write whose state the run's put back undoes would be made again by the next run, from the game's
// bytes: the gate console's scroll by the step its block sums each tick (TLazerFenceSw::draw_laser_beam), which the
// drawing would then add again every tick. One gated by state outside the block, which the put back keeps, is not
// made again: the forest's light shafts' and the key doors' beams' scroll once a tick for all of them, gated by a
// global the first render sets (TKomorebi::render, TObjDoorKey::draw_active_beam), which the game's later renders
// then skip. So the run's writes are logged, and when it changed a value, the run is tried again from the game's
// bytes, its draws muted: a model it writes again gets back its values from before the run, as the game's run then
// writes what it writes; any other keeps the run's.
//
// Begins the log, as a drawing run begins: each model the calling thread writes, with its values before the first
// write.
void preburst_models_keep(void);
// Whether the logged writes changed any model's values: 1 or 0.
int preburst_models_changed(void);
// The trial begins: a logged write now marks its model as written again.
void preburst_models_again(void);
// Ends the log: the models written again get back their values from before the run, and the others keep theirs.
void preburst_models_put_back(void);
// Evicts cached lazy models on memory-constrained consoles under OOM pressure; returns nonzero if memory was reclaimed.
int preburst_models_reclaim_ram(void* user);
// The game blended the models at models[0..count) of the tree at root, each such node's vertex list the sum of the
// same node's lists of the trees at samples[0..2] by weights[0..2] (blend_creation_proportion_shapes and its
// blend_shape_chunk_vertices, step 17g): the proportions of the character maker's preview and of each character the
// game loads its preview's samples for. For each walk the tree is bound under, the seam makes a morph of the tree's
// compiled model whose keys are the samples' (sl_ninja_morph_create), moving the blended nodes alone, once for a set of
// samples, while they are bound; the tree's draws then draw that morph at the weights (preburst_chunk_counts
// .shaped_trees), and a blend again at other weights changes no model. A walk whose morph cannot be made draws the
// game's path (preburst_models_counts.shape_failures, preburst_chunk_counts.shape_misses), and so does a draw of a
// blended model alone, which has no morph (shape_misses). The game still writes its bytes, which no draw on the kit
// reads. A load or free over the tree forgets its morphs. The game's thread, after the blend.
void preburst_models_shaped(const void* root, const void* const samples[3], const float weights[3],
                            const void* const* models, uint32_t count);

// One relocator's counts since the start.
typedef struct preburst_models_relocator_counts {
    uint64_t files;  // the files it relocated, each hashed once
    uint64_t found;  // of them, those the package has an entry of
    uint64_t empty;  // of those, the ones whose entry compiles nothing
    uint64_t trees;  // the trees it bound: one binding for the static walk and one for the motion walk
    uint64_t models; // the models it bound alone (SL_NINJA_COMPILE_MODEL)
    uint64_t misses; // the files no entry is of
} preburst_models_relocator_counts;

// The models' counts, for the port's report.
// The draw classes core has, SL_DRAW_CLASS_UNKNOWN to SL_DRAW_CLASS_HUD (sonar/render/frame.h).
#define PREBURST_DRAW_CLASSES 8

typedef struct preburst_models_counts {
    preburst_models_relocator_counts relocators[PREBURST_RELOCATORS];
    uint64_t reads;         // entries read
    uint64_t reused;        // loads whose models were read already, kept by their hash
    uint64_t released;      // entries whose models were released, unbound and past what is kept
    uint64_t failures;      // entries, models and binds that failed: each logged
    uint64_t unbinds;       // bindings unbound, by a free or a load over them
    uint64_t bindings;      // bindings held
    uint64_t units;         // entries whose models are held
    uint64_t idle;          // of them, those nothing binds, kept read for a load of their bytes again
    uint64_t models;        // models held
    uint64_t entry_bytes;   // the bytes of the entries held
    uint64_t model_bytes;   // the bytes sonarlib's allocator holds for the models held, as measured across their reads
    uint64_t sections;      // the sections of the models held
    uint64_t vertices;      // and their vertices
    uint64_t load_ns;       // nanoseconds in preburst_models_load: hashing, reading, binding
    uint64_t hash_ns;       // of them, hashing
    uint64_t unbound_draws; // draws of a model nothing bound
    uint64_t written;       // models the game wrote whose values are held (preburst_models_plist_scrolled and the rest)
    uint64_t unresolved_writes; // scrolls of a polygon list that no bound model has (preburst_models_plist_scrolled)
    uint64_t buffer_models;     // Ginja models a UvScrollBuffer collected (preburst_models_buffer_collected)
    uint64_t buffer_offsets;    // offsets of a UvScrollBuffer that collected any (preburst_models_buffer_offset)
    uint64_t list_stores;       // stores into a bound chunk model's polygon list (preburst_models_store8 and the rest)
    uint64_t unresolved_list_bytes; // stores and loads in no bound model's polygon list (preburst_models_store8...)
    uint64_t pair_lists;      // polygon lists a StripBufferPair collected, followed (preburst_models_strips_collected)
    uint64_t pair_unfollowed; // of them, those whose strips a uv offset does not move: each logged, drawn unmoved
    uint64_t pair_scrolls;    // scrolls of a StripBufferPair that collected any (preburst_models_strips_offset)
    // The bindings held, by the class of their units' models, sl_draw_class's order (step 17f).
    uint64_t class_bindings[PREBURST_DRAW_CLASSES];
    // The blends' (preburst_models_shaped).
    uint64_t shape_blends;           // blends of a tree bound under a walk
    uint64_t shape_unbound;          // blends of a tree bound under no walk, whose draws draw nothing
    uint64_t shapes;                 // trees blended, held
    uint64_t shape_morphs;           // morphs made, one a walk and set of samples
    uint64_t shape_reused;           // blends of a walk whose morph of the samples was made already
    uint64_t shape_failures;         // morphs that could not be made, a sample unbound among them: each logged
    uint64_t shape_held;             // morphs held
    uint64_t shape_unmatched_nodes;  // over the morphs made, sl_ninja_morph_counts': the sample's nodes that move none
    uint64_t shape_spread_vertices;  // and the vertices with a part the samples' moves cannot follow
    uint64_t shape_weight_changes;   // and the weighted writes drawn at the tree's own weight
    uint64_t shape_unmatched_models; // blended models no node of the tree's binding has
    uint64_t shape_shared; // blended models another binding binds too: drawn alone, the game's path; in another tree,
                           // unblended
    // The shape motions' (preburst_models_shape_motion, step 17g).
    uint64_t shape_motions;         // pairs of a shape motion and a tree's binding met, each once while both are held
    uint64_t shape_motion_morphs;   // of them, those whose morph was made
    uint64_t shape_motion_failures; // and those whose morph could not be made: each logged, drawn on the game's path
    uint64_t shape_motion_held;     // morphs held
    // The chunk trees and models of the host's memory drawn with no binding (preburst_models_compile_host).
    uint64_t host_tries;    // roots and walks tried, each once
    uint64_t host_compiles; // of them, those in a loaded image's data compiled and bound: each logged
    uint64_t host_failures; // and those whose compile or bind failed: each logged
} preburst_models_counts;
void preburst_models_get_counts(preburst_models_counts* out);
// Prints the counts as "preburst_models:" lines on stdout, each relocator's, and lists the misses by name and hash and
// the models drawn unbound, with the loaded block each lies in, for --models-report.
void preburst_models_print(void);

// --- The models' check (seam/model_check.cpp) ---------------------------------------------------------------------
// A test's check that the game writes no bound model's bytes that no seam reports (step 17g, --check-models): with it
// on, each draw of a bound tree hashes the bytes of the models its nodes bind, and a change since the model's last
// draw that no seam reported counts as unreported. Off forgets the hashes kept. The counts since the start:
typedef struct preburst_model_check_counts {
    uint64_t draws;      // bound trees' draws checked
    uint64_t models;     // models hashed at them, each once a draw
    uint64_t bytes;      // bytes hashed
    uint64_t reported;   // changes a seam reported (a texture slot, a blend), kept as the model's new hash
    uint64_t unreported; // changes no seam reported
    uint64_t unwalked;   // models a list or array of which had no end the check could find, hashed as far as it went
} preburst_model_check_counts;
void preburst_model_check(int32_t on);
void preburst_model_check_get_counts(preburst_model_check_counts* out);
// Prints the counts as a "preburst_model_check:" line on stdout, then a "preburst_model_check_unreported:" line for
// each of the first 32 models with an unreported change: its kind, its changes, the check's draw that found the first
// and the loaded file it lies in.
void preburst_model_check_print(void);

// --- The chunk draws (seam/chunk.cpp) -----------------------------------------------------------------------------

// The game's chunk-model draws on the Ninja kit (step 17d; docs/architecture.md, The chunk draws). Each of the game's
// five entry points, draw_chunk_object, draw_model_motion, draw_chunk_model, draw_model_blend_motion and
// draw_chunk_model_with_shape_motion, opens a draw with its tree's root before its walk, and end_chunk_draw closes it.
// The game's walk runs as it does on the console: it multiplies its matrices, hides nodes and calls its callbacks, and
// its leaf, draw_chunk_vertices_cached, hands each node's model and matrix to preburst_chunk_leaf instead of reading
// the model. The close draws the tree once, by sl_ninja_draw_chunk, on the model compiled at import and bound where the
// game loaded it (seam/models.cpp): one call a tree and a segment of its state, with a matrix a node. Draws nest, a
// node's callback drawing another tree, as a stack. Draws on the game's thread, one at a time.

// The walk a draw's entry point takes, which picks the binding of its root (sl_ninja_bindings_find).
enum {
    PREBURST_CHUNK_STATIC = 0, // draw_chunk_object: the tree as it lies, SL_NINJA_COMPILE_STATIC
    PREBURST_CHUNK_MOTION = 1, // draw_model_motion, draw_model_blend_motion: SL_NINJA_COMPILE_MOTION
    PREBURST_CHUNK_MODEL = 2,  // draw_chunk_model: a model alone, SL_NINJA_COMPILE_MODEL
    PREBURST_CHUNK_SHAPE = 3,  // a shape motion's tree with no morph (preburst_chunk_open_shape): the game's path
};

// The game's draw state at a leaf, which the kit's desc carries: model_render_flags, chunk_render_flags,
// ginja_draw_flags, model_material_color as r, g, b, a (1 the console's 256), material_alpha_compare_reference,
// chunk_polygon_flags_and_mask and _or_mask, and the texture list in current_render_context.
typedef struct preburst_chunk_state {
    uint32_t render_flags;
    uint32_t chunk_flags;
    uint32_t ginja_flags;
    float material_color[4];
    int32_t alpha_reference;
    uint16_t and_mask;
    uint16_t or_mask;
    const void* textures; // an NJS_TEXLIST*, or NULL
} preburst_chunk_state;

// A texture of the game's list, as the game loaded it: its texels and their GX format, size and header flags, and the
// name of its palette for a CI format, else -1.
typedef struct preburst_chunk_texture {
    const void* texels;
    uint32_t width;
    uint32_t height;
    uint32_t format;
    uint32_t flags;
    int32_t tlut;
} preburst_chunk_texture;

// Opens a draw of the tree at root by the walk, one of PREBURST_CHUNK_*, with the game's current matrix at its start.
void preburst_chunk_open(const void* root, int32_t walk, const float matrix[3][4]);
// draw_chunk_model_with_shape_motion's open (step 17g): the tree at root posed by the motion walk with its vertices
// moved by the shape motion at shape (an NJS_MOTION*) at frame. Its binding under the motion walk draws by the morph
// the shape motion makes of it (preburst_models_shape_motion) at the frame's weights, and the game's sampler then
// blends no vertex (preburst_chunk_shape_on_kit); a tree with no morph opens as PREBURST_CHUNK_SHAPE, and the game's
// path draws it. With no shape motion it opens as PREBURST_CHUNK_MOTION, as the game's walk is then the motion walk.
void preburst_chunk_open_shape(const void* root, const void* shape, float frame, const float matrix[3][4]);
// 1 when the draw open innermost is a shape motion's that the kit draws by its morph, so the node's vertex list the
// game's sampler would blend is read by no draw (sample_shape_node_vertices' override); else 0.
int preburst_chunk_shape_on_kit(void);
// The leaf's draw of the model at model with the game's matrix and state, and chunk_vertex_cache_flags with the index
// of chunk_vertex_cache_state (NULL without one), whose saved vertices it keeps as the matrices they were transformed
// by, and steps as the game's leaf does. Returns 1 when the seam took the draw, 0 when the game's leaf must draw it on
// its own path: a blended tree with no morph (preburst_models_shaped) or a shape motion's with none.
int preburst_chunk_leaf(const void* model, const float matrix[3][4], const preburst_chunk_state* state,
                        uint32_t cache_flags, int32_t* cache_index);
// Closes the draw preburst_chunk_open opened last: draws its tree on the kit, unless the draw distance mutes the draws
// (preburst_distance_muted).
void preburst_chunk_close(void);
// The looping motion that poses the draw preburst_chunk_open or preburst_ginja_open opened last: the frame its walk
// poses the nodes at and the motion's length, its nbFrame. Each node takes them as its phase (the kit's motion_frame),
// so its pose is never blended back across the whole loop where the frame wraps. An open sets none; a draw of a blend
// of two motions gives none. With no draw open it does nothing.
void preburst_draw_motion(float frame, uint32_t frames);

// The textures of the game's list at list (an NJS_TEXLIST*): how many, and the i'th as the game loaded it. Returns 0
// for a texture the list does not hold or that is not loaded. seam/texlist.cpp, on the game's types.
uint32_t preburst_chunk_list_count(const void* list);
int preburst_chunk_list_texture(const void* list, uint32_t i, preburst_chunk_texture* out);
// The polygon list of the game's chunk model at model (an NJS_CNK_MODEL*) with room bytes from it on, by the game's
// own type: NULL where the model does not fit. The models' seam matches a scrolled list against it, once a list
// (preburst_models_plist_scrolled). seam/texlist.cpp.
const void* preburst_chunk_model_polygon_list(const void* model, uint64_t room);

// The chunk draws' counts since the start, for the port's report and the tests.
typedef struct preburst_chunk_counts {
    uint64_t trees;           // draws opened
    uint64_t bound_trees;     // of them, with a binding of their root
    uint64_t unbound_trees;   // of them, with none: their leaves count unbound and draw nothing
    uint64_t shape_trees;     // of them, a shape motion's with no morph (step 17g): the game's path
    uint64_t nested;          // draws opened inside another
    uint64_t leaves;          // leaf calls inside an open draw
    uint64_t nodes;           // of them, drawn by a node of the binding
    uint64_t unbound_draws;   // of them, of a model no node of the tree's binding has, or of an unbound tree
    uint64_t repeats;         // of them, of a node drawn already in the draw
    uint64_t written_draws;   // of them, of a blended tree with no morph (shape_misses): the game's path
    uint64_t shape_draws;     // of them, a shape motion's with no morph: the game's path
    uint64_t sizing;          // of them, chunk_vertex_cache_flags' sizing pass (& 1), which draws nothing
    uint64_t pose_saves;      // of them, saving a pose (chunk_vertex_cache_flags & 2)
    uint64_t pose_draws;      // of them, drawing a saved pose (chunk_vertex_cache_flags & 4)
    uint64_t calls;           // sl_ninja_draw_chunk calls
    uint64_t failures;        // of them, failed: each logged
    uint64_t sections;        // the sections they drew
    uint64_t hidden_sections; // the sections of nodes not drawn they passed over
    uint64_t passed_over;     // the sections their pass or flags passed over
    uint64_t missing_textures;
    uint64_t path_changes;
    uint64_t extra_stages;
    uint64_t cpu_vertices;  // the vertices the kit summed on the CPU (sl_ninja_chunk_result.cpu_vertices)
    uint64_t hidden_nodes;  // the nodes of bound draws not drawn
    uint64_t no_view;       // bound draws with no scene's view to draw in
    uint64_t written_trees; // draws opened of a blended tree with no morph (shape_misses): the game's path whole
    // The bytes the game stored in polygon lists that their draws did not follow (sl_ninja_chunk_result
    // .unfollowed_writes, preburst_models_store8).
    uint64_t unfollowed_writes;
    // The Ginja draws' (step 17e), on the same stack and kit draw (preburst_ginja_open).
    uint64_t ginja_trees;           // Ginja draws opened
    uint64_t ginja_bound_trees;     // of them, with a binding of their root
    uint64_t ginja_unbound_trees;   // of them, with none: their leaves count unbound and draw nothing
    uint64_t ginja_nested;          // Ginja draws opened inside another draw
    uint64_t ginja_leaves;          // Ginja leaf calls inside an open Ginja draw, queued or not
    uint64_t ginja_queued;          // of them, through the queue (queue_model_draw_matrix)
    uint64_t ginja_nodes;           // of them, drawn by a node of the binding
    uint64_t ginja_unbound_draws;   // Ginja leaves of a model no node of the tree's binding has, or of an unbound tree
    uint64_t ginja_repeats;         // of them, of a node drawn already in the draw
    uint64_t ginja_flushes;         // flush_model_draw_queue calls inside an open Ginja draw the seam takes
    uint64_t ginja_calls;           // sl_ninja_draw_ginja calls
    uint64_t ginja_failures;        // of them, failed: logged
    uint64_t ginja_no_lists;        // runs of a draw's leaves under a lists mask of 0, which draw nothing: no call
    uint64_t ginja_sections;        // the sections they drew
    uint64_t ginja_hidden_sections; // the sections of nodes not drawn they passed over
    uint64_t ginja_passed_over;     // the sections their lists' blend and depth mode passed over
    uint64_t ginja_missing_textures;
    uint64_t ginja_extra_stages; // sections drawn without the stages the game adds after their records'
    uint64_t ginja_extra_drawn;  // sections drawn with them (preburst_draw_tev_stage)
    uint64_t ginja_logic_blends;
    uint64_t ginja_hidden_nodes; // the nodes of bound Ginja draws not drawn
    uint64_t ginja_no_view;      // bound Ginja draws with no scene's view to draw in
    uint64_t ginja_texgen_fixed; // leaves drawn with ginja_texcoord_gen_enabled set, which the kit does not read
    uint64_t ginja_texture_matrix_ignored; // GXLoadTexMtxImm loads of no texture matrix 0 to 9
    // The blended trees' (preburst_models_shaped, step 17g).
    uint64_t shaped_trees; // draws opened of a bound tree the game blended, drawn by its morph at the blend's weights
    uint64_t shape_misses; // of a blended tree with no morph of its walk or a blended model alone: the game's path,
                           // counted in written_trees
    // The shape motions' (preburst_chunk_open_shape, step 17g).
    uint64_t shape_motion_trees; // draws opened of a bound tree a shape motion moves, drawn by its morph at the frame
    // The values the game wrote to its models (preburst_models_plist_scrolled and the rest, step 17g).
    uint64_t value_draws;       // sl_ninja_draw_chunk calls of a tree with a model the game wrote, given its values
    uint64_t ginja_value_draws; // sl_ninja_draw_ginja calls of one
} preburst_chunk_counts;
void preburst_chunk_get_counts(preburst_chunk_counts* out);
// Prints the counts as "preburst_chunk:" lines on stdout, for --models-report.
void preburst_chunk_print(void);

// --- The Ginja draws (seam/chunk.cpp) -----------------------------------------------------------------------------

// The game's Ginja-model draws on the Ninja kit (step 17e; docs/architecture.md, The Ginja draws), on the chunk draws'
// stack, ids and kit draw. Each of the game's five entry points, draw_ginja_object, draw_ginja_model_with_motion,
// draw_ginja_model, draw_ginja_motion and draw_ginja_motion_link, opens a draw with its root before its walk and
// closes it when the walk returns. The game's walk runs as on the console, and its leaves, queue_model_draw_matrix for
// the two walks through Ginja's model queue and draw_ginja_model_lists for the others, hand each node's model and
// matrix here instead of loading GX's matrices and reading the model. The close draws the tree by sl_ninja_draw_ginja,
// one call a run of leaves in the same state, with GX's texture matrices, the lists from set_ginja_draw_list_mask and
// the flags from set_ginja_draw_flags and model_render_flags. The queue no longer draws at ten:
// flush_model_draw_queue hands the queue's last nodes to the draw, and neither it nor end_ginja_model_draw loads
// matrix memory. Draws on the game's thread, one at a time.

// The walks of the Ginja entry points, which pick the binding of the root as PREBURST_CHUNK_* do: PREBURST_CHUNK_STATIC
// (draw_ginja_object), PREBURST_CHUNK_MOTION (draw_ginja_model_with_motion, draw_ginja_motion and
// draw_ginja_motion_link) and PREBURST_CHUNK_MODEL (draw_ginja_model, whose root is one model), ORed with this for the
// two drawn through Ginja's model queue, draw_ginja_object and draw_ginja_model_with_motion (SL_NINJA_GINJA_QUEUED).
#define PREBURST_GINJA_QUEUED 0x100

// The game's Ginja draw state at a leaf, which the kit's desc carries: model_render_flags, ginja_draw_flags,
// ginja_draw_list_mask, model_material_color as r, g, b, a (1 the console's 256), material_alpha_compare_reference,
// ginja_blend_override, the texture list in current_render_context, ginja_texcoord_gen_enabled, and Ginja's post counts
// (ginja_material_cache's post_tev_stage_count and post_texgen_count).
typedef struct preburst_ginja_state {
    uint32_t render_flags;
    uint32_t ginja_flags;
    int32_t lists;
    float material_color[4];
    int32_t alpha_reference;
    uint32_t blend_override;
    const void* textures; // an NJS_TEXLIST*, or NULL
    int32_t texgen_fixed;
    int32_t post_stages;
    int32_t post_texgens;
} preburst_ginja_state;

// Opens a draw of the tree at root by the walk, PREBURST_CHUNK_STATIC, _MOTION or _MODEL, with PREBURST_GINJA_QUEUED
// or not, with the game's current matrix at its start.
void preburst_ginja_open(const void* root, int32_t walk, const float matrix[3][4]);
// A leaf's draw of the model at model with the game's matrix and state: queued 1 from queue_model_draw_matrix, 0 from
// draw_ginja_model_lists. The seam takes every leaf: one of a tree nothing bound, or outside a Ginja entry point's
// walk, is counted unbound and drawn by nothing. A queued node is drawn in the state of the tenth queued since the
// last, or of preburst_ginja_flush, as the console's queue draws it.
void preburst_ginja_leaf(const void* model, const float matrix[3][4], const preburst_ginja_state* state,
                         int32_t queued);
// flush_model_draw_queue's draw of the queue in the game's state: the nodes queued since the tenth are drawn in it.
// Outside a Ginja entry point's walk it does nothing, as nothing is queued there.
void preburst_ginja_flush(const preburst_ginja_state* state);
// Closes the draw preburst_ginja_open opened last: draws its tree on the kit, unless the draw distance mutes the
// draws (preburst_distance_muted), and leaves GX's blend, depth and alpha test (preburst_draw_*) and texture matrix 4
// as the console's draw leaves them.
void preburst_ginja_close(void);

// --- The set rows (seam/set_rows.c) ------------------------------------------------------------------------------

// Steps `count` set rows from the console's stride, `fields` bytes and a 32-bit pointer slot, into `host`, rows of
// `host_stride` bytes, each the console row's first `fields` bytes and then zeros: its pointer slot NULL. `fields` is
// the bytes before the row's pointer, and the host's row no shorter. `host` and `console` must not overlap. Any thread.
void preburst_set_rows_step(void* host, const void* console, int32_t count, int32_t fields, int32_t host_stride);

// The bytes of the buffer the game reads a drop mode's SetDataTable*.rel into, the console's 0x24B8
// (FloorWaveEvents.cpp:261,293,297) widened for the host's tables, whose pointers the importer widens
// (importer/walk.cpp, host_set_data_table): the largest of the release's five is 12,256 bytes (preburst_scene_files).
#define PREBURST_SET_DATA_TABLE_BYTES 0x3000

// --- The integrity record (seam/integrity.c) ----------------------------------------------------------------------

// The record the importer writes of what the game's integrity check would have found on the player's disc
// (importer/integrity.cpp), and the folder of the disc's files, in the package the adapter mounts as game:.
#define PREBURST_INTEGRITY_RECORD "game:preburst/integrity.txt"
#define PREBURST_INTEGRITY_FILES "game:files/"
// What preburst_integrity_file found of a file.
#define PREBURST_INTEGRITY_MISSING 0 // no line for it, a line that does not read, or no record
#define PREBURST_INTEGRITY_SIZED 1   // its console size; the check reads no CRC of it
#define PREBURST_INTEGRITY_CHECKED 2 // its console size and CRC-32
// The record's line for the disc file `name`, one of file_integrity_table's: its console size into *size and its CRC-32
// by the check's algorithm into *crc, 0 when it has none. A line that gives the size as "package" names a file the
// package holds as the console's bytes, so *size is that file's size in the package. The game's thread.
int preburst_integrity_file(const char* name, uint32_t* size, uint32_t* crc);

// --- MusyX's sound groups (seam/musyx.c) --------------------------------------------------------------------------

// The game's sndPushGroup of a group in the console's form, with the sizes of its project, sample directory and pool:
// the group converted to the host's order through kits/musyx and pushed. Returns what sndPushGroup returned, or 0,
// logged, when the group does not convert, which then reaches MusyX neither in its push nor in its pop. The game's
// thread.
uint32_t preburst_musyx_push(void* project, uint32_t project_size, uint16_t gid, void* samples, void* sdir,
                             uint32_t sdir_size, void* pool, uint32_t pool_size);
// The game's sndPopGroup: pops the last group pushed and frees its copies. Returns what sndPopGroup returned. The
// game's thread.
uint32_t preburst_musyx_pop(void);

// --- The boot (seam/boot.cpp) -------------------------------------------------------------------------------------

// The most phases preburst_phase_enter keeps; later ones are counted but not kept.
#define PREBURST_PHASES_KEPT 64
// Records that the game's main loop enters `phase`, an index of main_phase_table. The game's thread.
void preburst_phase_enter(int32_t phase);
// The phase the game's main loop entered last, or -1 before the first. Any thread.
int32_t preburst_phase_current(void);
// The phases entered so far, in order: copies up to `capacity` of them to `phases` and returns how many were entered,
// which may be more than it copied. Any thread.
uint32_t preburst_phases(int32_t* phases, uint32_t capacity);
// Runs the game's main, which ends by resetting the console (shutdown_and_reset_system) and returns only when the
// reset fails. The game's thread.
void preburst_game_run(void);
// Starts the disc's program at `path`, as the game's LaunchDol did by jumping into its image: the port has no other
// program, so the Dolphin SDK kit names it in the log and boots the disc again, at the logos
// (sl_dolphin_sdk_start_program). Never returns. The game's thread.
void preburst_start_program(const char* path);

// --- The boot's logos (seam/logos.cpp) ----------------------------------------------------------------------------

// Registers port.skip_logos, on by default: Start or A ends the boot's logo showing (preburst_logo_skip). Returns
// sl_settings_register's result. The main thread, before os starts.
int32_t preburst_logo_skip_register(void);
// For TLogo's run_task, each frame of a logo screen's (TAdSEGAlogo, TAdSoniclogo, TAdADXlogo), before the screen runs,
// with the screen's `stage`, its state: 0 while it fades in, 1 while it holds, 2 while it fades out. 1 when the screen
// is to end now, fading out from the level it shows, because Start or A on any controller, or the game's keyboard's
// confirm key, was pressed while it fades in or holds and no file read the game queued is left. 0 otherwise, and
// always with port.skip_logos off or not registered. The game's thread.
int32_t preburst_logo_skip(int32_t stage);

// --- Online play (seam/online.cpp, seam/online_lobby.cpp, seam/online_scenes.cpp) ------------------------------

// Registers port.online.server, the server the title's ONLINE GAME connects to: the name of an entry in
// config:servers.toml, or host[:port] (9103 when left out); empty, the default, for none. Returns
// sl_settings_register's result. The main thread, before os starts.
int32_t preburst_online_register(void);
// For TProtocol::set_server_info, in place of the game's table of Sega's servers: the chosen server's host,
// NUL-terminated, into `host` (`capacity` bytes, the game's 32), and its port into *port. 1, or 0 when no server is
// chosen, the one chosen cannot be used or its host does not fit, each logged: the game then answers "cannot resolve"
// and looks nothing up. The game's thread.
int32_t preburst_online_server(char* host, uint32_t capacity, uint16_t* port);
// For TProtocol::set_server_info, after the game's connect: its result, 0 connected, 1 the server did not answer, 2 the
// host was not found. Counted and logged. The game's thread.
void preburst_online_connected(int32_t result);

// A Hunter's License as the game takes it: the serial as 8 hexadecimal digits, the access key's 12 digits and the
// password's 1 to 8 letters and digits, each NUL-terminated.
typedef struct preburst_license {
    char serial[9];
    char access_key[13];
    char password[9];
} preburst_license;
// For TAdMultiChgGameModeGC::open_enter_serial_access_scene: the chosen server's license into *license, made for it on
// its first connect and kept with it, or the one written in its entry's license file: 1, and the license is in use
// (preburst_online_license_in_use) until the next call. 0, with *license zeroed and none in use, when no server is
// chosen, its entry takes the character's own license (`license = "save"`), or its license cannot be read or made
// (logged): the game's own scenes then take the character's or ask. The license's values are never logged. The
// game's thread.
int32_t preburst_online_license(preburst_license* license);
// 1 while a license from preburst_online_license is in use, so the game keeps it out of the character's save
// (store_serial_access_key's override). Any thread.
int32_t preburst_online_license_in_use(void);

// What the online seam did this run, for the port's report.
typedef struct preburst_online_counts {
    uint32_t connects;       // set_server_info calls given a server
    uint32_t refused;        // those given none
    uint32_t connected;      // connects whose server answered (result 0)
    uint32_t licenses_made;  // licenses made for a server
    uint32_t licenses_given; // licenses handed to the game
    int32_t last_result;     // the last connect's result, -1 before any
} preburst_online_counts;
void preburst_online_get_counts(preburst_online_counts* out);
// The server list of the game's online flow (seam/online_scenes.cpp): one server the player can pick, by the name
// port.online.server takes, and its address.
typedef struct preburst_online_choice {
    char name[65];
    char host[256];
    uint16_t port;
} preburst_online_choice;
// The servers to pick from into out[0..capacity): servers.toml's usable entries in the file's order, the first of each
// name, and before them the chosen host[:port] when servers.toml does not save it. Returns how many; *chosen (may be
// NULL) is the chosen one's index, -1 when none is chosen. The game's thread.
uint32_t preburst_online_servers(preburst_online_choice* out, uint32_t capacity, int32_t* chosen);
// Chooses the server port.online.server names (`name` as preburst_online_servers gives it): 1, 0 when it cannot be set
// (logged). The port's settings save it with the rest. The game's thread.
int32_t preburst_online_choose(const char* name);
// 1 when `text` is host[:port] (letters, digits, '.' and '-'; a port from 1 to 65535), 0 otherwise. Any thread.
int32_t preburst_online_address_valid(const char* text);
// Saves the server at `text` (host[:port]) to servers.toml as "host:port", unless an entry there has that name or that
// host and port, and chooses it: 1 saved or there already, 0 chosen but not saved (no config folder, as in a headless
// run, or the file cannot be written; logged), -1 not an address. The game's thread.
int32_t preburst_online_add(const char* text);
// 1 when the game is in a server's lobby, which the server's 67 entered (TLobby::lobby_entered_flag), with its lobby's
// and block's numbers in *lobby and *block (either may be NULL); 0 otherwise. A moment's values, read without a lock.
// Any thread.
int32_t preburst_online_lobby(int32_t* lobby, int32_t* block);

// License modes for a saved server entry (config:servers.toml `license` key).
enum {
    PREBURST_LICENSE_MADE = 0, // generated per server and kept in user:servers/<entry>/license.toml
    PREBURST_LICENSE_SAVE = 1, // use the GC memory card CharacterFile license
    PREBURST_LICENSE_FIXED = 2 // manually configured license in user:servers/<entry>/license.toml
};
// Full server preset record for the Online manager UI (seam/online_ui.cpp).
typedef struct preburst_online_entry {
    char name[65];
    char host[256];
    uint16_t port;
    uint8_t license_mode;
} preburst_online_entry;
// Lists saved server entries (and any ad-hoc chosen host[:port] first) with their license mode. Any thread.
uint32_t preburst_online_list(preburst_online_entry* out, uint32_t capacity, int32_t* chosen);
// Adds a new preset (old_name NULL/empty) or edits/renames an existing preset in servers.toml, migrating its license
// file on rename, and selects it: 1 saved, 0 IO/capacity error, -1 invalid fields, -2 duplicate nickname. Any thread.
int32_t preburst_online_save_entry(const char* old_name, const preburst_online_entry* entry);
// Deletes the saved server preset named `name` from servers.toml: 1 deleted, 0 not found or IO error. Any thread.
int32_t preburst_online_delete_entry(const char* name);
// 1 if the license (accepting 8-char hex or 10-digit decimal GC portal serial) is valid, 0 otherwise. Any thread.
int32_t preburst_online_license_valid(const preburst_license* license);
// Normalizes an 8-char hex or 10-digit GC portal decimal serial into 8 uppercase hex chars (`out_hex[9]`): 1 valid.
int32_t preburst_online_normalize_serial(const char* in, char out_hex[9]);
// Formats an 8-char hex (or 10-digit decimal) serial into the 10-digit decimal GC private server portal format.
void preburst_online_serial_to_decimal(const char* hex_serial, char out_dec[11]);
// Reads the stored Hunter's License for `server_name` without creating one: 1 found, 0 missing. Any thread.
int32_t preburst_online_get_license(const char* server_name, preburst_license* out);
// Validates and writes a Hunter's License for `server_name`: 1 written, 0 server/IO error, -1 invalid. Any thread.
int32_t preburst_online_set_license(const char* server_name, const preburst_license* in);
// Generates a fresh Hunter's License (and writes it to `server_name` if non-empty): 1 ok. Any thread.
int32_t preburst_online_generate_license(const char* server_name, preburst_license* out);

// Per-seat Hunter's License API for online split-screen (seat 0 = P1 top-level in license.toml, seats 1..3 =
// [seat.2]..[seat.4], or named [[profile]] + [seats] assignments inside the same user:servers/<entry>/license.toml).
int32_t preburst_online_seat_license(uint32_t seat, preburst_license* license);
int32_t preburst_online_get_seat_license(const char* server_name, uint32_t seat, preburst_license* out);
int32_t preburst_online_set_seat_license(const char* server_name, uint32_t seat, const preburst_license* in);
int32_t preburst_online_generate_seat_license(const char* server_name, uint32_t seat, preburst_license* out);

// Named per-player Hunter's License profiles stored inside user:servers/<entry>/license.toml so couch co-op players
// can keep pre-registered credentials separated by name and freely swap which player uses P1..P4.
#define PREBURST_MAX_LICENSE_PROFILES 16
typedef struct preburst_license_profile {
    char name[33];
    preburst_license license;
} preburst_license_profile;
// Lists saved profiles for `server_name` into out[0..capacity), and writes each seat's assigned profile index
// (0..count-1, or -1 if unassigned) into seat_profiles[0..3] (may be NULL). Returns profile count. Any thread.
uint32_t preburst_online_list_profiles(const char* server_name, preburst_license_profile* out, uint32_t capacity,
                                       int32_t seat_profiles[4]);
// Saves a new profile (old_name NULL/empty) or updates/renames an existing profile in server_name's license.toml:
// 1 saved, 0 server/IO/capacity error, -1 invalid fields, -2 duplicate profile name. Any thread.
int32_t preburst_online_save_profile(const char* server_name, const char* old_name,
                                     const preburst_license_profile* profile);
// Deletes the named profile from server_name's license.toml (unassigning any seat pointing to it): 1 deleted, 0 error.
int32_t preburst_online_delete_profile(const char* server_name, const char* profile_name);
// Assigns `profile_name` (or NULL/empty to unassign) to `seat` (0..3). If another seat already holds `profile_name`,
// swaps the two seats automatically so neither player's credentials are lost or duplicated. Returns 1 ok, 0 error.
int32_t preburst_online_assign_seat_profile(const char* server_name, uint32_t seat, const char* profile_name);

// Validates before connecting that all `seat_count` (1..4) active seats have valid licenses (under "fixed" or "save",
// using card_licenses[seat] for "save") and that no two active seats share a normalized serial number.
// Returns 1 if valid, or 0 with a human-readable explanation in `error_out`.
int32_t preburst_online_validate_party_licenses(const char* server_name, uint32_t seat_count,
                                                const preburst_license* card_licenses, char* error_out,
                                                uint32_t error_cap);

// Reads or updates the Hunter's License in the currently loaded GC Memory Card CharacterFile (seam/online_scenes.cpp).
int32_t preburst_memcard_get_license(preburst_license* out);
int32_t preburst_memcard_set_license(const preburst_license* in);
int32_t preburst_memcard_get_seat_license(uint32_t seat, preburst_license* out);
int32_t preburst_memcard_set_seat_license(uint32_t seat, const preburst_license* in);
// Memory Card slot index (0 = Slot A, 1 = Slot B) that `seat` (0..3) reads its character/license from.
int32_t preburst_memcard_seat_slot(uint32_t seat);
// Number of local players queued for the current online session (1 for 1P, 2..4 for online split-screen).
uint32_t preburst_online_party_size(void);

// Telemetry snapshot for online split-screen runs (emitted by adapter/preburst_port.c under --network when active).
typedef struct preburst_online_split_state {
    int32_t active;
    int32_t in_game;
    int32_t seat_count;
    int32_t view_count;
    int32_t companions_connected;
    int32_t companions_in_lobby;
    int32_t companions_in_game;
    int32_t games_entered;
    int32_t capacity_refusals;
    int32_t seat_clients[4];
    int32_t seat_pads[4];
    int32_t seat_floors[4];
    float seat_pos[4][3];
    uint32_t outbound_6x_by_seat[4];
    uint32_t inbound_6x_dropped_echoes;
    uint32_t inbound_6x_dropped_dups;
} preburst_online_split_state;
void preburst_online_split_get_state(preburst_online_split_state* out);

// --- Online & System Settings Overlay Bridge (seam/online_ui.cpp) -------------------------------------------------
// Registers the interactive "Online" RmlUi page (mouse + real keyboard + controller). Main thread after sl_ui_init.
void preburst_online_ui_register(void);
// Registers sonarlib's memory card manager and PSO's single-character importer on the Saves page (seam/card_ui.cpp).
void preburst_card_ui_register(uint32_t save_store_id);
void preburst_card_ui_unregister(void);
// Registers PSO's lossless save-storage codec so encrypted save payloads compress cleanly in console stores
// (seam/card_ui.cpp).
void preburst_card_codec_register(void);
void preburst_card_codec_unregister(void);
// 1 when the interactive RmlUi overlay is available (windowed play), 0 headless. Any thread.
int32_t preburst_ui_available(void);
// 1 while an overlay open request is pending or the RmlUi overlay is currently visible. Any thread.
int32_t preburst_ui_is_open(void);
// Requests the main thread to open the full sonarlib settings overlay (Options -> System Settings). Any thread.
void preburst_ui_open_settings(void);
// Requests the main thread to open the compact Players & Controllers sheet (Options -> Players). Any thread.
void preburst_ui_open_players(void);
// Requests the main thread to open the compact Online & Hunter's License manager (Title Options). Any thread.
void preburst_ui_open_online_manage(void);
// Requests the main thread to open the compact Online server connect modal (Online Game). Any thread.
void preburst_ui_open_online_connect(void);
// Connect modal outcome: 0 pending, 1 connect chosen server, -1 cancelled. Any thread.
int32_t preburst_ui_online_connect_result(void);
// Services pending open requests, publishes overlay visibility, and updates the native high-res chat HUD.
void preburst_ui_poll_main(float delta_seconds);

// --- Local co-op Multi Mode seating & overlay coordination (seam/coop_seat.cpp) -----------------------------------
void preburst_coop_set_windowed(int32_t windowed);
void preburst_coop_poll_main(void);
void preburst_coop_char_select_enter(void);
void preburst_coop_char_select_poll(int32_t ready_count);
void preburst_coop_char_select_leave(int32_t restore_shared);
int32_t preburst_coop_ui_suppressed(void);

// --- Real Keyboard -> GameCube ASCII Keyboard SI Seam (seam/keyboard.cpp) -----------------------------------------
// Extra virtual pad button bits merged onto a keyboard's pad port during cursor-menu navigation / subwindow close.
enum {
    PREBURST_KB_EXTRA_UP = 1u << 0,
    PREBURST_KB_EXTRA_DOWN = 1u << 1,
    PREBURST_KB_EXTRA_LEFT = 1u << 2,
    PREBURST_KB_EXTRA_RIGHT = 1u << 3,
    PREBURST_KB_EXTRA_B = 1u << 4,
    PREBURST_KB_EXTRA_A = 1u << 5
};
// Attaches the virtual GC ASCII keyboard on SI channel 3, registers the "PSO PC" keyboard preset, and installs the
// window input hook. Main thread, windowed.
void preburst_keyboard_init(void);
// Reference-counted modal GC text-entry control (TKeyBoardControl) enter/leave hooks. Game thread.
void preburst_keyboard_control_enter(void);
void preburst_keyboard_control_leave(void);
// Marks whether the Title Screen cheat-code detector (TItemReverseTechCtrl) is active. Game thread.
void preburst_title_cheats_set(int32_t active);
// Marks whether PSO's original Y-button TWindowChat keyboard/composer is currently open. Game thread.
void preburst_keyboard_chat_active_set(int32_t active);
// Marks whether the game is currently in gameplay (for in-game F2-F12 shortcuts). Game thread.
void preburst_keyboard_in_game_set(int32_t active);
// 1 while in active gameplay (0 on title screen / character select / frontend). Any thread.
int32_t preburst_keyboard_is_in_game(void);
// 1 when an interactive cursor menu is open for `port`'s viewport (seam/windows.cpp), 0 during open field play.
int32_t preburst_windows_cursor_menu_open(int32_t port);
// 1 when a standalone in-game sub-window (shop, bank, tekker, warp, quest board, quick menu) is open for `port`
// without the Start main menu (seam/windows.cpp), so Escape routes to Cancel (B).
int32_t preburst_windows_standalone_menu_open(int32_t port);
// Updates the physical pad port -> split-screen viewport mapping published for lock-free input-hook queries.
void preburst_windows_set_port_view(int32_t port, int32_t view);
// Clears published in-game cursor/standalone menu masks when leaving gameplay.
void preburst_windows_clear_menu_state(void);
// Returns any active PREBURST_KB_EXTRA_* virtual pad bits for physical port `port` (0..3), clearing one-shot tap
// latches when `consume` is nonzero. Game thread (override/update_controller_input.cpp); 0 headless.
uint32_t preburst_keyboard_pad_extra_buttons(int32_t port, int32_t consume);
// Sets or clears virtual pad extra button bits (`PREBURST_KB_EXTRA_*`) on `port` (0..3).
void preburst_keyboard_extra_set(int32_t port, uint32_t mask, int32_t down);
// Queues a one-shot virtual pad button tap (e.g. mouse wheel scroll) on `port` (0..3).
void preburst_keyboard_extra_tap(int32_t port, uint32_t mask);

// --- Optional Free Camera & Single Main Mouse Toggle (seam/camera_mouse.cpp) --------------------------------------
// Registers port.input.free_camera and port.input.mouse_controls. Main thread, before os starts.
int32_t preburst_controls_register(void);
// Installs sonarlib pointer & wheel hooks for `window_id`. Main thread, windowed.
void preburst_mouse_init(uint64_t window_id);
// Syncs relative mouse mode (cursor grab in open gameplay, free cursor in menus/overlay). Main thread each frame.
void preburst_mouse_update_window(void);
// Returns latest window-space pointer position (x, y).
void preburst_mouse_get_position(float* x_out, float* y_out);
// Returns 1 and latest pointer position when the mouse moved since the last menu hover check.
int32_t preburst_mouse_take_hover_move(float* x_out, float* y_out);
// Returns the cached client window size (width, height) in pointer coordinates.
void preburst_mouse_window_size(float* w_out, float* h_out);
int32_t preburst_free_camera_enabled(void);
int32_t preburst_mouse_controls_enabled(void);
// Steps free right-stick camera yaw/pitch for `view` using `port`'s C-Stick. Returns 1 if active.
int32_t preburst_camera_free_step(int32_t view, int32_t port, int32_t close_up, int32_t* yaw_io, float* eye_y_io,
                                    float* eye_z_io);
// Handles host mouse button events (1 = left -> A, 3 = right -> B) when mouse_controls is on and 1 local view runs.
int32_t preburst_mouse_handle_button(uint32_t button_code, int32_t down, int32_t raw_port);

// --- In-Game Keyboard Chat Bar (seam/chat_bar.cpp) ----------------------------------------------------------------
// Processes a host keyboard event for the lower-left chat bar: returns 1 if consumed. Window thread (input hook).
int32_t preburst_chat_handle_key(uint16_t hid, uint32_t modifiers, int32_t down, int32_t cursor_menu_open,
                                 int32_t allow_space_open);
// Advances chat timers and flushes any queued submission through PSO's original chat_accept_submission. Game thread.
void preburst_chat_tick(int32_t original_chat_active);
// Clears in-game chat bar state when leaving gameplay (TWindowChat destructor). Game thread.
void preburst_chat_leave_game(void);
// Mirrors a chat line added to PSO's original chat log into the fading recent-line panel. Game thread.
void preburst_chat_on_log_line(const char* text);
// Legacy game-thread render hook (no-op: chat renders natively on sonarlib's high-res HUD layer).
void preburst_chat_render(void);
// Updates the native high-res RmlUi chat HUD with smooth per-frame fadeouts. Main thread before sl_ui_frame.
void preburst_chat_present(float delta_seconds);

// --- The players (seam/player.cpp) --------------------------------------------------------------------------------

// The position of player_slot_table[slot], the game's player in that slot, as x, y and z in `xyz`: 1, or 0 when the
// slot holds no player or is past the table's 12. A moment's values, read without a lock. Any thread.
int preburst_player_position(uint32_t slot, float* xyz);

// --- The floors (seam/floor.cpp) ----------------------------------------------------------------------------------

// Asks for a floor to start on, for the tests: episode 1 or 2, floor 0 to 17 of floor_map_registry's
// (FloorTransition.cpp and FloorMapSelection.cpp: in Episode I floor n is area n, in Episode II area 18 + n). Before
// the game's thread starts. At the first update of the offline game (phase 14) where the game stands on Pioneer 2,
// floor 0, in that episode, with the local player made and no floor change asked for, preburst_floor_poll asks the game
// for the floor as the quest VM's go_floor opcode does; floor 0, Pioneer 2 itself, is asked for by nothing but the
// menus. Never called, nothing changes.
void preburst_floor_start(int episode, int floor);
// After each update of the game's main loop. The game's thread.
void preburst_floor_poll(void);
// The floor the game stands on: the episode the menus chose (selected_episode, plus 1), the current floor and its area
// (get_current_floor_area, area_initializer_dispatch_table's index); the game's updates since boot, counted by
// preburst_floor_poll (actor_frame_tick starts again at each area's load), at the ask, and at the first update after it
// on the floor asked for with its load done, or -1; and now. A moment's values, read without a lock. Any thread.
typedef struct preburst_floor_state {
    int32_t episode;
    int32_t floor;
    int32_t area;
    int32_t asked_tick;
    int32_t arrived_tick;
    int32_t tick;
} preburst_floor_state;
void preburst_floor_get(preburst_floor_state* state);
// Asks for the rooms' pass on the floor preburst_floor_start named, for a test under the sanitizer (--rooms). Before
// the game's thread starts. 300 updates after the floor's load, preburst_floor_poll puts the local player at each
// object row of the floor for 15 updates (so an event's collision is stood on and begins its room's first wave), at
// each room's middle of the scene for 60 and at the enemy rows 50 units apart for 60, each time as the quest VM's
// p_setpos does, kept from harm as its set_slot_invincible does; then, for each room and wave with a row no event
// made, at that row for 90, where the rows are made as its unhide_obj and unhide_ene do. No enemy is killed, so what an
// event does after its wave's end (a door, the next wave by the event's own stream) is not run. Never called, nothing
// changes.
void preburst_floor_rooms(void);
// The pass: its state; the scene's rooms and those the game found the player in at a stay's end
// (find_section_at_position), with the lowest room id not among them or -1; the stays begun; the floor's object and
// enemy rows and those seen with an object at a stay's end; the room-and-wave groups the pass asked the game to make
// and the objects and enemies it made for them; the floor's events and those begun. A moment's values, read without a
// lock. Any thread.
enum {
    PREBURST_ROOMS_OFF = 0,     // never asked for
    PREBURST_ROOMS_WAITING = 1, // asked for, the floor not yet settled
    PREBURST_ROOMS_RUNNING = 2,
    PREBURST_ROOMS_DONE = 3, // every stay ended
    PREBURST_ROOMS_LEFT = 4  // the game took the player off the floor before that
};
typedef struct preburst_rooms_state {
    int32_t state;
    int32_t rooms;
    int32_t reached;
    int32_t missed;
    int32_t stops;
    int32_t objects;
    int32_t objects_made;
    int32_t enemies;
    int32_t enemies_made;
    int32_t groups;
    int32_t unhidden_objects;
    int32_t unhidden_enemies;
    int32_t events;
    int32_t events_begun;
} preburst_rooms_state;
void preburst_floor_rooms_get(preburst_rooms_state* state);
// Asks for the fights' pass on the floor preburst_floor_start named, for a run whose input script fights (--fights).
// Before the game's thread starts. 300 updates after the floor's load, preburst_floor_poll puts the local player at the
// first row of each room and wave of the floor's enemy rows in their order, as p_setpos does, kept from harm for 60
// updates as set_slot_invincible does, and stays until every row of it is gone for good, then 90 updates more, or a
// limit (5400 updates unless asked otherwise); a wave with no row made after 60 updates is made as unhide_ene makes it.
// Each update the player's HP is under a quarter of its most, or under one and a half times the most it lost in one
// update so far, the pass restores it as the restore_hp opcode does; a player killed all the same is revived after 240
// updates as a mag's Reverser at death revives its owner, the stay held meanwhile; a player that moved less than 10
// units in 300 updates while the group's nearest live enemy is farther than 40 is put at that enemy, as p_setpos puts
// it. A level of 1 or more sets the player to that level first, as a battle's char_level rule sets it
// (TObjPlayer::apply_battle_level_reset); 0 keeps the character's own. A limit of 1 or more is the updates a group may
// take (a boss's), 0 the 5400. Never called, nothing changes.
void preburst_floor_fights(int32_t level, int32_t limit);
// Asks the fights' pass, after preburst_floor_fights, to go on past the floor's last group as a party leaves a boss's
// arena (--fights-exit): it waits up to 3600 updates for an area warp of the floor that leads off it to live (a
// TObjAreaWarp of any kind on a live object row), puts the player at the first such row as p_setpos does, and waits up
// to 3600 updates more for the game's own warp window, confirmed by the input's A, to change the floor; 300 updates
// on the floor the player lands on end the pass, as does the game's leaving the offline game for an ending (an ending's
// warp changes the main phase, not the floor). Never called, the pass ends after the last group.
void preburst_floor_fights_exit(void);
// The pass: its state (PREBURST_ROOMS_*); the groups (rooms and waves) of the floor's enemy rows and the group the pass
// is at; the rows; those made, and those gone for good; the stays begun; the groups left with every row gone and those
// left at the limit; the rows the pass made; the times it restored the player, put it at an enemy and revived it; with
// preburst_floor_fights_exit, the floor's live area warps leading off it when the pass took one, that warp's row type
// and destination floor (TObjAreaWarp::dest_floor), or -1 when none lived, the updates from the pass's leaving the last
// group to the first update an area warp lived (0 or less: it lived by then), the floor the player landed on, or -1,
// and the main phase the game went to instead (an ending, MainPhase.h), or -1. A moment's values, read without a lock.
// Any thread.
typedef struct preburst_fights_state {
    int32_t state;
    int32_t groups;
    int32_t group;
    int32_t enemies;
    int32_t made;
    int32_t defeated;
    int32_t stops;
    int32_t cleared;
    int32_t timed_out;
    int32_t unhidden;
    int32_t restored;
    int32_t reached;
    int32_t revived;
    int32_t warps;
    int32_t warp;
    int32_t warp_to;
    int32_t warp_after;
    int32_t landed;
    int32_t phase;
} preburst_fights_state;
void preburst_floor_fights_get(preburst_fights_state* state);

// One item of a player's inventory, as the game's own records of it (TPlyInventoryItem, the records a character save
// keeps): its data1 bytes, which lie in the wire's order on either machine, its id, its data2, a word the game holds by
// value (the console's value in the host's order), and the record's flags (8: equipped).
typedef struct preburst_player_item {
    uint8_t data1[12];
    uint32_t id;
    uint32_t data2;
    uint32_t flags;
} preburst_player_item;

// What a player has: the floor the game is on (current_floor_index: 0 Pioneer 2, 1 Forest 1), HP and TP and their
// maximums (TObjChara), the level (from 0), experience and meseta (its player_stats), and its inventory's items in the
// game's order.
typedef struct preburst_player_state {
    int32_t floor;
    int32_t hp, hp_max, tp, tp_max;
    int32_t level, exp, meseta;
    uint32_t item_count;
    preburst_player_item items[30];
} preburst_player_state;

// The state of player_slot_table[slot] in `state`: 1, or 0 when the slot holds no player or is past the table's 12.
// The items come from the player's TPlyItem::run_state_query, as a character save takes them, which uses the game's
// globals: call it on the game's thread, as at the retrace that ends a headless run (watch_run).
int preburst_player_state_get(uint32_t slot, preburst_player_state* state);

// The game's state the console comparison reads (sonarlib's sl-capture trace, docs/testing.md), for --state-trace:
// into `out`, a line ending in '\n', the columns' names a tab apart when `header` is nonzero, else their values now in
// hex as the console's memory holds them, "-" for one the game has not: the tick (actor_frame_tick), the main phase,
// the floor, port 0's PADStatus as two words, rand's state, the object table's counts, the first player's position
// (the floats' bits), direction, mode, HP, maximum HP, TP, level, EXP, meseta and item count, the object table's first
// 16 slots' ids, kinds and HP, and the first difficulty's quest flags, 32 words. tests/console_state.watch names the
// same columns at the console's addresses. Returns the tick. The game's thread, or a tick boundary.
int32_t preburst_state_trace_line(char* out, uint32_t size, int header);

// --- The draw distance (seam/distance.cpp) ---------------------------------------------------------------------------

// sonarlib's sonar.video.draw_distance on the game's hiding by distance, for the drawing alone (seam/distance.cpp;
// sonarlib's docs/rendering.md, Distance and detail). Off, the default, every function here gives the game's own
// answer and changes nothing. On, the game's tree walks (override/TObject_render_nodes.cpp and
// TObject_render_deferred_nodes.cpp) draw each object of a pool through preburst_distance_render, and the game's tests
// of a distance (the view depth in TObjBase::update_object_view_visibility and classify_actor_view_detail and in
// is_point_on_screen, the corpse marks' TDeadSpot::render, the boxes' CameraDistanceFade::update_visibility, the map's
// cull in TScene::render) ask preburst_distance_within or preburst_distance_factor whether the drawing reaches further.
// With the display wider than the game's 4:3 (sl_render_get_widening above 1, widescreen on), the same walks run, and
// the game's tests of the screen's left and right edges (TObjBase::update_object_view_visibility,
// classify_actor_view_detail, is_point_on_screen, and the camera's, the well's, the bridges' and the doors' own) ask
// preburst_distance_on_screen whether the drawing shows what the game hides past them. With that wider display, or
// with sonarlib's shadows or added lights drawn (sl_render_get_shadow_throw's way or sl_render_get_reach not 0), those
// tests, the same tests of what lies behind the eye and the map's cull ask preburst_distance_near whether a thing the
// game hides beside or behind the view lies near enough to it to show, to light it or to cast a shadow into it. The
// game's thread.

// As the game's frame ends, after its submit (preburst_frame_end), so that all of the next frame's draws answer by the
// settings that frame's start applied: reads the setting and the display's widening, and drops the drawing's bytes the
// frame kept.
void preburst_distance_frame(void);
// From THeap's alloc and free (override/THeap_heap_alloc.cpp, THeap_heap_free.cpp): a block taken at `block`, `size`
// the bytes the game asked for, or with a size of 0 the block freed.
void preburst_distance_block(const void* block, uintptr_t size);
// Calls fn(object), the game's draw of an object, when `game` is nonzero, the game drawing it. With the setting on and
// the object a pool block, the object is drawn for the drawing, its block, rand's state and the game's draw state
// (preburst_draw_state_keep) saved, with the hooks below answering by the setting and `draw` saying whether the
// drawing draws it, a block the drawing changed earlier in the frame drawn from the drawing's bytes; when the drawing
// differed from the game's, the block, rand's state and the draw state are put back, and the models' values the run
// changed are tried (preburst_models_keep), and fn is called again where `game` is nonzero, its draws muted, so the
// game keeps what its own draw writes. Calls inside a call are drawn the way it is.
void preburst_distance_render(void* object, int game, int draw, void (*fn)(void*));
// Renders one independent sub-object (`object`) inside an outer dispatcher's render (such as
// TEquippedItemDrawTask::render or TEquippedWeaponDrawTask::render iterating over equipped TItems), suspending the
// outer dispatcher's unmodified draw run so each item owns its own undo log, unseen mark, and muted game replay.
void preburst_distance_render_each(void* object, void (*fn)(void*));
// Adds the pool block holding `address` (such as a weapon's TItemEffectWeapon trail or shared trail vertex buffer) to
// the active drawing run's undo log so a muted game replay restores it cleanly without persisting it to drawing copies.
void preburst_distance_touch(const void* address);
// The setting's factor on a distance of the object whose bytes hold `member`, while it is drawn for the drawing, else
// 1. A hook that uses it to change what the drawing gets calls preburst_distance_differs, unless it puts back all it
// changed before the object's draw ends, as the map's cull does (override/TScene_render.cpp).
float preburst_distance_factor(const void* member);
// Tells preburst_distance_render that the drawing differs from the game's.
void preburst_distance_differs(void);
// Whether the drawing draws what the game hides past `limit`, at `distance`, both squared when `squared` is nonzero:
// 1 while the object whose bytes hold `member` is drawn for the drawing and `distance` is within the limit times the
// factor (squared), else 0, the game's answer. A NULL member asks for the object drawn now, whatever it is: for a test
// that writes nothing and that only renders call (is_point_on_screen, which asks for a mag at its owner's centre).
int preburst_distance_within(const void* member, float distance, float limit, int squared);
// Whether the drawing shows what the game hides past the screen's edges `left` and `right`, at screen x `x` (the
// game's screen is 640 wide): 1 while the object whose bytes hold `member` (NULL as for preburst_distance_within) is
// drawn for the drawing, the display is wider than 4:3, and x is within the edges moved out by 320 times the widening
// less 1, the display's added side; else 0, the game's answer. The widening is the one preburst_distance_frame read.
int preburst_distance_on_screen(const void* member, float x, float left, float right);
// Whether the drawing keeps a thing the game hides beside or behind the view, the sphere that bounds its drawing at
// `view` in the eye's space (the game's current matrix) with `radius`: nonzero while the object whose bytes hold
// `member` (NULL as for preburst_distance_within) is drawn for the drawing, the display is wider than 4:3 or sonarlib
// draws shadows or added lights, the draws hold a perspective projection (preburst_draw_projection), and by each of the
// display's sides, the game's 4:3 ones widened by the widening, its top and bottom, and the eye's plane, the sphere
// lies within its radius, where it may show, or within its radius and the lights' reach (sl_render_get_reach), where
// its light reaches the view, or, at some place along its sweep from its centre by its radius times the way the key
// light throws its shadow (sl_render_get_shadow_throw, turned into the eye's space by the camera's view,
// preburst_view_current_camera), within its radius and the shadow's spread, where its shadow may fall into the view: 1
// while the display is wider than 4:3 and it may show, 3 where it only lights the view, and 2 where its shadow may fall
// into the view and it shows nothing there, or at the game's 4:3 where it may show, as the view stays the game's; else
// 0, the game's answer. What lies farther shows nothing, gives no light there and casts no shadow into the view. The
// widening is the one preburst_distance_frame read, the reach and the way the frame's. A hook that uses it to change
// what the drawing gets calls preburst_distance_differs, unless it puts back all it changed before the object's draw
// ends, as the map's cull does (override/TScene_render.cpp).
int preburst_distance_nearness(const void* member, const float view[3], float radius);
// preburst_distance_nearness for the object being drawn: the object whose bytes hold `member`, or with NULL the run's,
// its sphere the one its test takes, at the place it stands with the radius the game gives it, which need not bound its
// drawing (a tall tree's rises far above it): it shades the view while it lies within its radius and the shadow's throw
// (the way's length and the spread, times its radius) of the view on every side, whichever way the light falls, and
// lights it within its radius and the lights' reach, as preburst_distance_nearness's sphere. Where it answers 2, the
// object's draws from then on, and those of its drawing runs in the frame's later passes (the deferred draws, the
// second pass), are recorded unseen (sl_frame_unseen): sonarlib leaves them out of the view's own pass and keeps them
// for the shadows and the lights the view takes. Where it answers 3, they are recorded for their light alone
// (sl_frame_unseen_light), and sonarlib keeps only those that may give light; an object whose drawing runs in a frame
// gave none is answered 0 for until its next try (preburst_distance_dark). Where it answers 1, they are seen again.
int preburst_distance_near(const void* member, const float view[3], float radius);
// Records the open frame's draws from now on unseen (sl_frame_unseen) when `unseen` is 1, for their light alone
// (sl_frame_unseen_light) when it is 2, else seen: for a hook that draws apart what preburst_distance_nearness answered
// 2 or 3 for, as the map's cull does. A drawing run gives back at its end the mark it found; each frame starts seen.
void preburst_distance_unseen(int unseen);
// The open frame's draws so far recorded for their light alone and kept (sl_frame_unseen_light's count), 0 without a
// frame open: a hook compares it before and after it draws a thing for its light alone, and tells
// preburst_distance_tried.
uint32_t preburst_distance_light_draws(void);
// Notes that the thing `key` (an address that names it, such as its flags) was drawn for its light alone in the open
// frame, and whether it gave light (`gave` nonzero); nothing without a frame open. As the frame ends, a thing that gave
// none in any of the frame's tries is dark, and one that gave some is not.
void preburst_distance_tried(const void* key, int gave);
// Whether the thing `key` is dark: tried for its light alone and gave none, so a hook leaves it out where it would draw
// it for its light alone. Each dark thing is tried again in one frame of every 64, its own, so a lamp lit later, or a
// thing at an address reused, is found again.
int preburst_distance_dark(const void* key);
// Forgets every dark thing: for a hook whose keys name another map's things now.
void preburst_distance_forget_dark(void);
// Whether preburst_distance_near may answer nonzero for the object whose bytes hold `member` (NULL as for
// preburst_distance_within): for a hook that would work out where a thing lies only to ask it.
int preburst_distance_reaches(const void* member);
// Whether sonarlib draws shadows or added lights that reach outside the view (sl_render_get_shadow_throw's way or
// sl_render_get_reach not 0) while the object whose bytes hold `member` (NULL as for preburst_distance_within) is drawn
// for the drawing: for a hook that keeps a thing for the reach alone, as the map's cull does its sections
// (override/TScene_render.cpp).
int preburst_distance_lit(const void* member);
// The `active` a talk object's render shows (a TOQuestTalkBase: the Rico capsules' cone, the lab capsules' light), in
// seam/player.cpp on the game's types. The game's update_active_state sets it, for activation 1, while a player stands
// within 70 across the ground on the object's floor, which the update reads to offer the talk and the renders read to
// draw the lit model. While the object is drawn for the drawing, its state the one that still tests (0), the test
// answers out to 70 times the factor and the drawing differs; else, and for the game, it is `active`.
int32_t preburst_distance_talk_active(void* talk);
// 1 while the game's draw of an object runs again for the game alone: the chunk, Ginja, strip and screen seams record
// nothing and take no id (preburst_object_draw_id), so the object's draws keep the ids of its one drawn run.
int preburst_distance_muted(void);
// Copies the `size` bytes at `member`, inside `object`'s block, into `out` as the drawing holds them this frame: the
// drawing's bytes when it changed the block earlier in the frame, else the bytes there.
void preburst_distance_drawn(const void* object, const void* member, void* out, uintptr_t size);
// Adds the state hashes' entries of the game's pools, every live block's size and bytes with its pointers left out
// (seam/distance.cpp, hash_pools), of rand's state and of the game's draw state (preburst_draw_state_state_add;
// sonar/dev/state.h), for --state-hashes: 1, or 0 when sonarlib refused one. After sl_init.
int preburst_distance_state_add(void);
// The state of the game's rand, MSL's (override/rand.c). Any time.
unsigned long* preburst_rand_state(void);

// --- The game's draw state (seam/draw_state.cpp) ---------------------------------------------------------------------

// The globals the game's model draws read, which a render sets for the draws after it and which carry from one object
// to the next: the Ginja and chunk models' render flags, polygon masks, material colour, alpha compare reference and
// unlit flag, and the copies a render keeps of them while it draws with its own (the game's
// pso/render/model_render_state.h and render_util.h, and Ginja's ginja/MaterialAlphaCompare.h and
// ginja/RenderSbssGlobals.h). State whose setters write GX's as well, as the depth and alpha settings do, is left as
// the drawing set it, with GX's own. A render reads them and may keep them in its block, as TObjPlayer's
// RenderMaterialState keeps the colour and flags it finds, so preburst_distance_render puts them back with rand's
// state: a drawing run that sets them where the game's run does not would otherwise leave the drawing's values to the
// objects the game renders next. On the game's types, so it links only with the game. The game's thread.

// Keeps the game's draw state, as a drawing run begins.
void preburst_draw_state_keep(void);
// Puts back the draw state preburst_draw_state_keep kept, before the game's run of the object.
void preburst_draw_state_put_back(void);
// Adds the state hashes' entry of the game's draw state (sonar/dev/state.h), for --state-hashes: 1, or 0 when
// sonarlib refused it. After sl_init.
int preburst_draw_state_state_add(void);

// --- Native Sofdec movie playback from the imported package (seam/movie.cpp) -----------------------------------------
void preburst_movie_install_hooks(void);
void preburst_movie_set_auto_end(int32_t enable);
int32_t preburst_movie_is_auto_end(void);
void preburst_movie_probe_file(const char* filename);
int32_t preburst_movie_is_ending(void);
void preburst_movie_draw_frame(void);

#if defined(__DREAMCAST__)
// Streaming single-chunk GVM / PRS-GVM archive loaders: read one GVRT texture at a time into a compact reusable buffer
// instead of materializing a 1-2 MiB whole-archive buffer in 16 MB Dreamcast Main RAM.
int32_t preburst_load_gvm_stream(int32_t (*read_fn)(void* ctx, void* dst, uint32_t len), void* ctx, void* texlist);
int32_t preburst_load_prs_gvm_stream(const uint8_t* prs_src, void* texlist);
// Decodes a static CI4/CI8 texture against its already-loaded palette straight into a resident VRAM texture keyed by
// `token`; returns 1 on success so the caller can release the large Main-RAM CI pixel buffer.
int32_t preburst_texture_loaded_ci_direct(const void* token, const void* src_texels, uint32_t width, uint32_t height,
                                          int32_t format, int32_t mipmap, int32_t tlut_name);
// Maps a read-only VFS package file slice directly onto a Dolphin ARAM range (zero Main RAM).
int32_t preburst_aram_map_file(uint32_t ar_addr, uint32_t size, const char* vfs_path, uint64_t file_offset);
// Pushes a MusyX sound bank whose `.samp` blob is streamed straight from `game:files/sound.bin` AFS entry `afs_index`
// into Dreamcast AICA SPU RAM or VFS-backed ARAM without allocating a Main-RAM staging buffer.
uint32_t preburst_musyx_push_afs_samp(void* project, uint32_t project_size, uint16_t gid, int32_t afs_index, void* sdir,
                                      uint32_t sdir_size, void* pool, uint32_t pool_size);
#endif

#ifdef __cplusplus
}
#endif

#endif
