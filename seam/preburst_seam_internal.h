// SPDX-License-Identifier: GPL-3.0-or-later
// What the seams of the game's frame, its screen's draws, its scene's view and its textures hand one another
// (seam/frame.c, screen.c, view.c and texture.c), on sonarlib's types. Only the seams include it; the game's overrides
// reach them through preburst_seam.h.
#ifndef PREBURST_SEAM_INTERNAL_H
#define PREBURST_SEAM_INTERNAL_H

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

#ifdef __cplusplus
}
#endif

#endif
