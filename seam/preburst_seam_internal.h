// SPDX-License-Identifier: GPL-3.0-or-later
// What the seams of the game's frame, its screen's draws and its textures hand one another (seam/frame.c, screen.c and
// texture.c), on sonarlib's types. Only the seams include it; the game's overrides reach them through preburst_seam.h.
#ifndef PREBURST_SEAM_INTERNAL_H
#define PREBURST_SEAM_INTERNAL_H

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
