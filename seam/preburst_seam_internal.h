// SPDX-License-Identifier: GPL-3.0-or-later
// What the seams of the game's frame, its screen's draws, its scene's view, its textures, its models, its chunk draws,
// its lights and 3D strips, its objects and its draw distance hand one another (seam/frame.c, screen.c, view.c,
// texture.c, models.cpp, chunk.cpp, lights.c, strip.cpp, objects.cpp and distance.cpp), on sonarlib's types. Only the
// seams and their tests include it; the game's overrides reach them through preburst_seam.h.
#ifndef PREBURST_SEAM_INTERNAL_H
#define PREBURST_SEAM_INTERNAL_H

#include "preburst_seam.h"

#include <sonar/kit/ninja/ninja.h>
#include <sonar/kit/ninja/screen.h>
#include <sonar/render.h>
#if defined(SONAR_WITH_UI)
#include <sonar/ui.h>
#endif

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The frame preburst_frame_begin opened and preburst_frame_end has not yet submitted, or NULL. The game's thread.
sl_frame* preburst_frame_open(void);

// Ends the screen's frame, before the frame is submitted: the open run recorded, and the textures' frame ended
// (preburst_texture_frame_end). The game's thread.
void preburst_screen_frame_end(void);

// The draws' state the game set last (preburst_draw_*), which the scene's view reads. The game's thread.
const sl_ninja_screen_state* preburst_screen_state(void);
// The rectangle of the game's 2D the 3D drawn now belongs to: 1, with rect its x, y, width and height on the console's
// frame and *anchor the sl_anchor its 2D took, from a preburst_draw_anchor_window or preburst_draw_anchor_place to the
// next preburst_draw_anchor; 0 otherwise. The game's thread.
int preburst_draw_tie(float rect[4], uint32_t* anchor);
// Closes the screen's open run, recording it into the open frame, so that what the frame records next comes after it
// (sl_ninja_screen_flush). The game's thread.
void preburst_screen_flush(void);
// Draws count vertices of a GX primitive as the game's 3D, into view, the scene's view whose view matrix is camera, in
// the draws' state, with map 0's texture when textured: one frame mesh of id and one draw of the effects' class
// (sl_ninja_screen_draw_world), a line of line_width sixths of a pixel as quads that wide. *untextured is 1 when the
// draw is textured and its texels make no texture. SL_ERROR_INVALID_ARGUMENT, nothing recorded, with no frame open, a
// primitive GX does not take, or no kit object. The game's thread.
sl_result preburst_screen_draw_world(sl_view view, const sl_mat34* camera, uint64_t id, uint32_t line_width,
                                     int32_t gx_primitive, const preburst_screen_vertex* vertices, uint32_t count,
                                     int* untextured);
// The draws preburst_screen_draw_world recorded with GX's TEV past the state's one stage (preburst_draw_tev_counts).
uint64_t preburst_screen_tev_draws(void);
// The 2D draws the screen's kit took since the start, for whether a window drew (seam/windows.cpp). The game's thread.
uint64_t preburst_screen_drawn(void);
// The game's windows laid out on the display (sonarlib's sl_panel_layout), made at the first call; NULL when it cannot
// be made. Its blocks are those of the windows' layer since it began (preburst_windows_layer). Each split-screen
// viewport (0..3) keeps an independent layout; preburst_panel_layout() returns viewport 0's. The game's thread.
sl_panel_layout* preburst_panel_layout(void);
sl_panel_layout* preburst_panel_layout_for(int32_t viewport_index);
// Sets the active split-screen tile sub-rectangle in logical 640x480 frame pixels (width/height 0 for whole frame)
// and its tile ordinal (0 for whole frame, 1..4 for split tiles) on the screen's draws state. The game's thread.
void preburst_screen_set_tile(int32_t x, int32_t y, uint32_t width, uint32_t height, uint32_t tile_id);
// Sets the active viewport index (0..3) whose panel layout is queried for layer draws outside windows.
void preburst_screen_set_viewport(int32_t viewport_index);
// Ties the game's 2D drawn until the next preburst_draw_anchor, and the views opened meanwhile, to a window's place
// from preburst_panel_layout: its block's rectangle, anchor, UI scale and offset (seam/windows.cpp).
void preburst_draw_anchor_place(const sl_panel_place* place);
// Sets the widening preburst_draw_backdrop_columns reports in place of sl_render_get_widening (> 0), or restores
// sl_render_get_widening (<= 0): for the tests, whose null sink widens nothing. The game's thread.
void preburst_screen_set_widening(float widening);
// The windows' layers begun (preburst_windows_layer), one a frame: the frame a window drew in (seam/windows.cpp).
uint64_t preburst_windows_frame(void);

// GX's TEV as the game set it through the TEV seams (preburst_draw_tev_stage, preburst_draw_texgen,
// preburst_draw_indirect_stages, preburst_draw_indirect, preburst_draw_tev_indirect, preburst_draw_indirect_matrix,
// preburst_draw_tev_counts), one state for every draw, held as GX holds its registers: the counts, the stages,
// generators and stages' uses of the indirect stages the game set, each by its bit, the indirect stages and matrices.
// generation moves at each change. The screen's strips and the Ginja draws (seam/chunk.cpp) read it.
typedef struct preburst_tev {
    uint8_t stage_count, texgen_count, indirect_count;
    uint32_t stages_set, texgens_set, uses_set;
    sl_ninja_ginja_stage stages[16];
    sl_ninja_ginja_texgen texgens[8];
    sl_ninja_indirect_stage indirects[4];
    sl_ninja_tev_indirect uses[16];
    float matrices[3][2][3];
    int8_t exps[3];
    uint32_t generation;
} preburst_tev;
// The TEV the game set (seam/screen.c). The game's thread.
const preburst_tev* preburst_draw_tev(void);
// Copies the projection the draws hold (preburst_draw_projection) to out: 1 for a perspective one, 0 for an
// orthographic one (seam/screen.c). The game's thread.
int32_t preburst_draw_held_projection(float out[4][4]);

// The scene's view (seam/view.c). Opens the scene's view when a 3D draw came since the last call
// (preburst_draws_left) and no scene view of the state is open; each of the draws' state setters for the projection,
// viewport, scissor and scissor offset calls it before it changes the state. The game's thread.
void preburst_view_sync(void);
// A screen draw begins: the scene's view is synced, and the next 3D draw opens a view after the screen's. The game's
// thread.
void preburst_view_screen(void);
// The frame begins, with its clear's view `clear`, to which it gives the clear's id: the views' counts start again,
// and a frame of a new phase blends nothing. The game's thread.
void preburst_view_frame_begin(sl_frame* frame, sl_view_desc* clear);
// A draw reads the texels of the scene's last capture (preburst_view_capture): its copy is recorded when it is this
// frame's and not yet recorded, and a read in a later frame has the captures recorded at their frames' ends from here
// until a frame with no such read (preburst_view_frame_end). 1 when the copy target holds the capture, 0 when the host
// did not record it, so the target holds an older copy. Called by the textures' watch (preburst_texture_watch). The
// game's thread.
int preburst_view_capture_read(void);
// The frame ends: its capture is recorded when no draw read it and a draw of this frame or the last read a capture of
// an earlier frame, as the next frame's draws may; else it is dropped. The game's thread.
void preburst_view_frame_end(void);
// The lights of the scene the game keeps as data and draws no glow for, its actors' light objects, given to the
// frame's first scene view `view` as core's lights of the scene while the added lights are on (seam/scene_lights.cpp);
// nothing with them off. seam/view.c calls it once a frame. The game's thread.
void preburst_scene_lights_give(sl_frame* frame, sl_view view);

// The texture bound to map, as core's, and how it is sampled into *sampler: the zero handle, with *sampler zeroed,
// when nothing is bound or its texels make no texture. Made again only when the map was bound to other texels or
// sampling, its palette was loaded, its texels changed, or a frame began since it was last made. The game's thread.
sl_texture preburst_texture_bound(uint32_t map, sl_sampler_desc* sampler);
// The size in texels of the texture bound to map, width then height, as its GXTexObj gives it, into size: 0 and 0 with
// nothing bound. The game's thread.
void preburst_texture_bound_size(uint32_t map, uint16_t size[2]);
// Watches texels, the copy target's of the scene's capture: each read of them, by a map's texture
// (preburst_texture_bound) or a list's (preburst_texture_of), calls preburst_view_capture_read; NULL, or a write to the
// texels (preburst_draw_texels_changed), ends the watch. The game's thread.
void preburst_texture_watch(const void* texels);
// 0 when map is bound to the watched texels and their copy target does not hold the game's last copy to them
// (preburst_view_capture_read), which a draw then does not read; else 1. The game's thread.
int preburst_texture_held(uint32_t map);
// Ends the textures' frame: core's textures nothing has drawn for 30 frames are released, and each map's texture is
// found again when next drawn. The game's thread.
void preburst_texture_frame_end(void);
// The binds preburst_texture_check found stale since the start. The game's thread.
uint64_t preburst_texture_stale(void);
// Core's texture that a copy of the frame writes in place of the game's width x height texels at texels, which the game
// copies to in the GX texture format `format` (GXSetTexCopyDst's): made at the first copy, and again at a copy of
// another size. A map bound to the texels, and a list's texture of them (preburst_texture_of), sample it from then on,
// until the game writes or frees them (preburst_draw_texels_changed). The zero handle when core refuses it, or past 8
// targets. The game's thread.
sl_texture preburst_texture_copy_target(const void* texels, uint32_t width, uint32_t height, uint32_t format);
// The texture of the texels at texels as the game loaded them, width x height of the GX format, with their levels when
// mipmapped and the palette named tlut for a CI format (preburst_draw_tlut), as core's, through the same cache as the
// bound maps': the zero handle when they make no texture, or a CI format's palette is not loaded. Made again only when
// its palette was loaded, its texels changed, or a frame began since it was last made. The game's thread.
sl_texture preburst_texture_of(const void* texels, uint32_t width, uint32_t height, uint32_t format, int mipmap,
                               int32_t tlut);

// The scene's view for a model's draw on the kits (seam/chunk.cpp): opened as a 3D draw's would be, when none of the
// draws' state is open, with its world-to-eye matrix into *view. The zero handle when the frame or core refuses it.
// The game's thread.
sl_view preburst_view_draw(const sl_mat34** view);
// The pass the draws are drawn in: 0 for the whole screen's scene, else its views' tag (sl_view_ids_next), the game's
// shadow pass's or a split screen tile's. The game's thread.
uint32_t preburst_view_pass(void);

// The binding of the tree at root under the kit's walk (0, SL_NINJA_COMPILE_MOTION or SL_NINJA_COMPILE_MODEL), or
// NULL. A search of the table, without the lock. The game's thread.
const sl_ninja_binding* preburst_models_find(const void* root, uint32_t walk);
// Advances the per-frame LRU clock for Dreamcast lazy model eviction. Called once per submitted frame.
void preburst_models_frame(void);
// A chunk tree or model the game's code defines in its own data, at root in a loaded image's data in the host's memory,
// which no load binds (the NJS_OBJECT debug_cylinder_object points at, the executable's), compiled once at its first
// draw under walk (0, SL_NINJA_COMPILE_MOTION or SL_NINJA_COMPILE_MODEL) from the host structures
// (sl_ninja_compile_chunk_host) and bound at root for the run: the binding, or NULL. A root and walk is tried once, and
// each compiled or failed is logged and counted (host_compiles, host_failures). A root in the console's memory, or on
// the host's stack or heap, whose bytes may change under the same address, is never compiled here: NULL. The game's
// thread, as the draws.
const sl_ninja_binding* preburst_models_compile_host(const void* root, uint32_t walk);
// The binding's owner for its draws' ids (sl_id_make): the same in every run for a root in the console's memory or
// in a loaded image's data.
uint64_t preburst_models_owner(const sl_ninja_binding* binding);
// Where the model at model lies, for a log: the loaded file's relocator, name, hash and offset, the console's memory
// and its offset, or the host's memory, into place, size bytes with its end. Any thread.
void preburst_models_place(const void* model, char* place, size_t size);
// The models' check (preburst_model_check, seam/model_check.cpp): a draw of the bound tree binding, of Ginja models
// when ginja is not 0, hashes its models' bytes, on the game's thread; a seam's write to the model at model was
// reported, which the model's next draw takes as its bytes; and a load or free over [start, start + size) forgets the
// hashes in it, on any thread. Each does nothing with the check off.
extern int32_t preburst_model_check_active;
void preburst_model_check_draw(const sl_ninja_binding* binding, int32_t ginja);
void preburst_model_check_written(const void* model);
void preburst_model_check_forget(const void* start, uint64_t size);
// Binds a model the caller compiled, under the unit hash `hash`, as a load's bind does: for the tests, whose trees no
// relocator loads. 1, or 0 when the bind fails.
int preburst_models_bind_compiled(const void* root, uint32_t walk, const sl_ninja_model* model,
                                  const sl_ninja_binding_node* nodes, uint32_t count, uint64_t hash);
// The values the game wrote to the models of the binding's tree (preburst_models_plist_scrolled,
// preburst_models_ginja_scrolled, preburst_models_ginja_slot, preburst_models_store8 and the rest), as a draw on the
// kit takes them: one entry a write of a model, by the first node that draws it. They stay until the next call.
typedef struct preburst_models_values {
    const sl_ninja_uv_offset* uv_offsets; // NULL for none
    uint32_t uv_offset_count;
    const sl_ninja_texture_write* texture_writes; // NULL for none
    uint32_t texture_write_count;
    const sl_ninja_list_write* list_writes; // a chunk model's; NULL for none
    uint32_t list_write_count;
} preburst_models_values;
// The values of the binding's tree into *out: 1, or 0 with *out empty when the game wrote none of its models, which a
// tree learns without a search while no model is written. A search of the written models, a node, without the lock.
// The game's thread.
int preburst_models_tree_values(const sl_ninja_binding* binding, preburst_models_values* out);
// The morph the binding's tree draws by, and its weights (preburst_models_shaped): 1, with *morph and weights[0..2]
// set; -1 when the game blended the tree but holds no morph of the binding's walk and model, or the binding is a
// blended model's alone (SL_NINJA_COMPILE_MODEL), whose draws take the game's path; 0 when the game blended none of
// it. A search without the lock. The game's thread.
int preburst_models_shape(const sl_ninja_binding* binding, const sl_ninja_morph** morph, float weights[3]);
// The morph of the tree bound as binding under the motion walk that the shape motion at shape moves
// (draw_chunk_model_with_shape_motion, step 17g), and its weights at frame into weights[0..SL_MESH_MAX_MORPH_TARGETS):
// the count of weights, with *morph set, or 0 where none can be made, whose draw takes the game's path. The morph is
// made at the pair's first draw from the motion's keys (sl_ninja_shape_create, by preburst_shape_motion_rows) and kept
// until a load or free over the motion or the tree; one that cannot be made is logged and not tried again. The game's
// thread.
uint32_t preburst_models_shape_motion(const sl_ninja_binding* binding, const void* shape, float frame,
                                      const sl_ninja_morph** morph, float* weights);
// Destroys the morphs preburst_models_shaped and preburst_models_shape_motion made, before core's render module stops:
// for the tests, through preburst_chunk_release. The game's thread.
void preburst_models_release_shapes(void);
// The first row_count rows of the shape motion at shape (an NJS_MOTION*) as the game's sampler reads them
// (sample_shape_vertices, set_shape_motion_row_stride's override) into rows, and the keys they hold into
// keys[0..key_capacity) where all fit, a row's keys pointing into the motion: the count of keys the rows hold, 0 for a
// motion that moves no vertex and no normal. seam/texlist.cpp, on the game's types.
uint32_t preburst_shape_motion_rows(const void* shape, sl_ninja_shape_row* rows, uint32_t row_count,
                                    sl_ninja_shape_key* keys, uint32_t key_capacity);

// The id of a draw of `key` (a model's binding's owner, a strip's key, a light's slot) in the innermost object open
// (seam/objects.cpp, preburst_object_begin): core's of the object and the key, or of the key alone outside every
// object, with a count of that pair's draws in the frame (sl_owner_id); 0 with no frame open. The key is the pass's
// own in any pass but the whole screen's scene (preburst_view_pass), so each pass counts its draws apart. The game's
// thread.
uint64_t preburst_object_draw_id(uint64_t key);
// The innermost object open (preburst_object_begin) as its place, the same in every run; 0 outside every object and
// deeper than the objects kept. The game's thread.
uint64_t preburst_object_open(void);
// Begins in `frame`, which has just opened, the objects open (preburst_object_begin) as core's owners, and ends them
// before it is submitted, to begin them again in the next. The game's thread.
void preburst_object_frame_begin(sl_frame* frame);
void preburst_object_frame_end(sl_frame* frame);

// Ends the strips' frame (seam/strip.cpp): the ids' counts start again. The game's thread.
void preburst_strip_frame_end(void);
// The ids of the strips drawn in the last frame ended, in the order they were drawn, into *out: how many. For the
// tests. The game's thread.
uint32_t preburst_strip_frame_ids(const uint64_t** out);

// Ends the chunk draws' frame: the kit's draw advances and the ids' counts start again. The game's thread.
void preburst_chunk_frame_end(void);
// The ids of the kit's chunk draws in the last frame ended, in the order they were drawn, into *out: how many. For the
// tests. The game's thread.
uint32_t preburst_chunk_frame_ids(const uint64_t** out);
// Releases the kit's draw and the materials it made, before core's render module stops: for the tests, as the port
// ends without stopping it. The next chunk draw makes another. The game's thread.
void preburst_chunk_release(void);

// Resets per-tile draw-distance overrides (copies, unseen list, and unseen mark) when switching split-screen viewports
// so an object culled in one player's tile never hides or alters the same object in another player's tile.
void preburst_distance_tile(void);
// The display's widening the draw distance's hooks answer by (seam/distance.cpp, preburst_distance_on_screen), in place
// of the sl_render_get_widening that preburst_distance_frame read, until the next preburst_distance_frame: for the
// tests, whose null sink widens nothing. The game's thread.
void preburst_distance_set_widening(float widening);
// The reach outside the view the draw distance's hooks keep by (seam/distance.cpp, preburst_distance_near): from now
// on, the lights' reach `lights` and a shadow's spread `share` and way `way` (in the world, in a caster's radii; NULL
// for none), in place of sonarlib's sl_render_get_reach and sl_render_get_shadow_throw; a `lights` below 0 gives
// sonarlib's back. For the tests, whose null sink reaches nothing. The game's thread.
void preburst_distance_set_reach(float lights, float share, const float* way);
// The mark the draw distance's seam gives the draws from now on (preburst_distance_near, preburst_distance_unseen): 0
// seen, 1 unseen, 2 for their light alone, with a frame open or not: for the tests. The game's thread.
int preburst_distance_marked(void);

// The lights and the fog of a draw on the kits (seam/lights.c, step 17f). Each light of `mask`, bit n for light slot
// n as the last load left it (preburst_light_load), becomes a light of the open frame, turned from the eye space the
// game computed it in to the world by the inverse of `view`, the view the draw's desc takes (world to eye; NULL is the
// identity): lights[n] is its handle, the zero handle for a light not in the mask, one never loaded, or one the frame
// refused. A light of the frame with the same values in the same view is taken again. Returns the lights filled, the
// highest in the mask plus 1, and 0 with no frame open or an empty mask. Each call counts as a draw for the lights'
// held and between counts (preburst_lights_frame_end). The game's thread.
uint32_t preburst_lights_record(uint32_t mask, const sl_mat34* view, sl_light lights[8]);
// The fog GX's registers hold, as core's: *fog its sl_fog, *fog_range 1 with the range adjustment, and params' fog
// values; the rest of params is left as it is. The game's thread.
void preburst_fog_for_draw(uint8_t* fog, uint8_t* fog_range, sl_combiner_params* params);
// The camera's view, world to view, as the scene's views take it (seam/view.c). The game's thread.
const sl_mat34* preburst_view_current_camera(void);

// The class of a draw of `binding`'s models (seam/models.cpp, step 17f): the class a seam set over the draws, when it
// set one, else the class of the unit it binds, its file's by the importer's class table (importer/rules.cpp), which
// the store's entry holds; SL_DRAW_CLASS_UNKNOWN for NULL. The game's thread.
struct sl_ninja_binding;
sl_draw_class preburst_models_draw_class(const struct sl_ninja_binding* binding);
// Sets the class of the draws after it over their units' classes, SL_DRAW_CLASS_UNKNOWN for none, and returns the
// class set before, which the seam sets again when its draws end. The game's thread.
sl_draw_class preburst_draw_class_over(sl_draw_class cls);

// What a draw on the kits is lit and fogged by, as GX would light and fog it now (seam/lights.c, step 17f).
typedef struct preburst_draw_lighting {
    sl_light lights[8];    // GX's lights 0 to light_count - 1, by preburst_lights_record
    uint32_t light_count;  // entries of lights filled
    uint32_t light_mask;   // the lights the game's GXSetChanCtrl enables, bit n for light n
    uint8_t ambient[2][4]; // the channels' ambient and material registers, RGBA (preburst_channel_colors)
    uint8_t material[2][4];
    uint8_t fog; // preburst_fog_for_draw's
    uint8_t fog_range;
    sl_combiner_params params; // the fog's values, the rest zero
} preburst_draw_lighting;
// Fills *out for a draw in `view`, the view its desc takes (world to eye; NULL is the identity): the light mask the
// game's gx_chan_ctrl_light_mask holds, the lights of that mask as the frame's, the channels' colors and the fog.
// Counts as one draw for the lights' counts. The game's thread.
void preburst_lighting_for_draw(const sl_mat34* view, preburst_draw_lighting* out);

#if defined(SONAR_WITH_UI)
// Summary of one PSO character slot listed by preburst_card_ui_list_characters (seam/card_ui.cpp).
typedef struct preburst_character_entry {
    uint32_t slot;
    char name[64];
    char summary[128];
} preburst_character_entry;

// Direct entry points for the PSO single-character transfer section registered by preburst_card_ui_register
// (seam/card_ui.cpp).
uint32_t preburst_card_ui_list_characters(const char* source, preburst_character_entry* out, uint32_t capacity);
sl_result preburst_card_ui_import_character(const char* src_source, uint32_t src_slot, const char* dst_card,
                                            uint32_t dst_slot);
#endif

#ifdef __cplusplus
}
#endif

#endif
