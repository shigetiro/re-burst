// sonar-override: psov3 .text:0x8033EE10 seam
// The SDK's GXSetTexCoordGen out of line, as TIndirectEffectDrawTask.cpp has it: the game's lines minus GX, which
// leaves none. Its one caller, TIndirectEffectDrawTask::setup_projection_tex_matrix, is a seam that hands its
// coordinate generator to the draws' seams (preburst_draw_texgen), so nothing calls it.
#include "preburst_seam.h"

static void set_tex_coord_gen(GXTexCoordID dst_coord, GXTexGenType func, GXTexGenSrc src_param, u32 mtx) {}
