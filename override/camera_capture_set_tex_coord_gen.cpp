// sonar-override: psov3 .text:0x800847D4 seam
// The SDK's GXSetTexCoordGen out of line, as CameraCapture.cpp has it: the game's lines minus GX, which leaves none.
// Its callers, draw_screen_quad, draw_textured_screen_quad, render_projected_shadow_receiver, setup_capture_blend_tev
// and setup_particle_tev, are seams that give their draws to the screen's seams and set any coordinate generator there
// (preburst_draw_texgen), so nothing calls it.
#include "preburst_seam.h"

static void set_tex_coord_gen(GXTexCoordID dst, GXTexGenType func, GXTexGenSrc src, u32 mtx) {}
