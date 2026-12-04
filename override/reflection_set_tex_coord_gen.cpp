// sonar-override: psov3 .text:0x8029F5B0 seam
// The SDK's GXSetTexCoordGen out of line, as reflection.cpp has it: the game's lines minus GX, which leaves none. Its
// one caller, setup_projection_texture, is a seam that hands its coordinate generator to the draws' seams
// (preburst_draw_texgen), so nothing calls it.
#include "preburst_seam.h"

static void set_tex_coord_gen(GXTexCoordID dst_coord, GXTexGenType func, GXTexGenSrc src_param, u32 mtx) {}
