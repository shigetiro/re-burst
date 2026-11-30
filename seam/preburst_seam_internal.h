// SPDX-License-Identifier: GPL-3.0-or-later
// What the seams of the game's frame, its screen's draws, its scene's view, its textures, its models and its chunk
// draws hand one another (seam/frame.c, screen.c, view.c, texture.c, models.cpp and chunk.cpp), on sonarlib's types.
// Only the seams and the tests include it; the game's overrides reach them through preburst_seam.h.
#ifndef PREBURST_SEAM_INTERNAL_H
#define PREBURST_SEAM_INTERNAL_H

#include <sonar/kit/ninja/ninja.h>
#include <sonar/kit/ninja/screen.h>
#include <sonar/render.h>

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
// Closes the screen's open run, recording it into the open frame, so that what the frame records next comes after it
// (sl_ninja_screen_flush). The game's thread.
void preburst_screen_flush(void);

// The scene's view (seam/view.c). Opens the scene's view when a 3D draw came since the last call
// (preburst_gx_draws) and no scene view of the state is open; each of the draws' state setters for the projection,
// viewport, scissor and scissor offset calls it before it changes the state. The game's thread.
void preburst_view_sync(void);
// A screen draw begins: the scene's view is synced, and the next 3D draw opens a view after the screen's. The game's
// thread.
void preburst_view_screen(void);
// The frame begins, with its clear's view `clear`, to which it gives the clear's id: the views' counts start again,
// and a frame of a new phase blends nothing. The game's thread.
void preburst_view_frame_begin(sl_frame* frame, sl_view_desc* clear);

// The texture bound to map, as core's, and how it is sampled into *sampler: the zero handle, with *sampler zeroed,
// when nothing is bound or its texels make no texture. Made again only when the map was bound to other texels or
// sampling, its palette was loaded, its texels changed, or a frame began since it was last made. The game's thread.
sl_texture preburst_texture_bound(uint32_t map, sl_sampler_desc* sampler);
// Ends the textures' frame: core's textures nothing has drawn for 30 frames are released, and each map's texture is
// found again when next drawn. The game's thread.
void preburst_texture_frame_end(void);
// The binds preburst_texture_check found stale since the start. The game's thread.
uint64_t preburst_texture_stale(void);
// The texture of the texels at texels as the game loaded them, width x height of the GX format, with their levels when
// mipmapped and the palette named tlut for a CI format (preburst_draw_tlut), as core's, through the same cache as the
// bound maps': the zero handle when they make no texture, or a CI format's palette is not loaded. Made again only when
// its palette was loaded, its texels changed, or a frame began since it was last made. The game's thread.
sl_texture preburst_texture_of(const void* texels, uint32_t width, uint32_t height, uint32_t format, int mipmap,
                               int32_t tlut);

// The scene's view for a draw on the kits that reaches no GX stub (seam/chunk.cpp): opened as a 3D draw's would be,
// when none of the draws' state is open, with its world-to-eye matrix into *view. The zero handle when the frame or
// core refuses it. The game's thread.
sl_view preburst_view_draw(const sl_mat34** view);

// The binding of the tree at root under the kit's walk (0, SL_NINJA_COMPILE_MOTION or SL_NINJA_COMPILE_MODEL), or
// NULL. A search of the table, without the lock. The game's thread.
const sl_ninja_binding* preburst_models_find(const void* root, uint32_t walk);
// The binding's owner for its draws' ids (sl_id_make): the same in every run for a root in the console's memory.
uint64_t preburst_models_owner(const sl_ninja_binding* binding);
// Binds a model the caller compiled, under the unit hash `hash`, as a load's bind does: for the tests, whose trees no
// relocator loads. 1, or 0 when the bind fails.
int preburst_models_bind_compiled(const void* root, uint32_t walk, const sl_ninja_model* model,
                                  const sl_ninja_binding_node* nodes, uint32_t count, uint64_t hash);
// Whether a node's model of the binding's tree is marked written (preburst_models_written). Any thread.
int preburst_models_tree_written(const sl_ninja_binding* binding);

// Ends the chunk draws' frame: the kit's draw advances and the ids' counts start again. The game's thread.
void preburst_chunk_frame_end(void);
// The ids of the kit's chunk draws in the last frame ended, in the order they were drawn, into *out: how many. For the
// tests. The game's thread.
uint32_t preburst_chunk_frame_ids(const uint64_t** out);
// Releases the kit's draw and the materials it made, before core's render module stops: for the tests, as the port
// ends without stopping it. The next chunk draw makes another. The game's thread.
void preburst_chunk_release(void);

#ifdef __cplusplus
}
#endif

#endif
