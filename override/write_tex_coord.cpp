// sonar-override: psov3 .text:0x80084824 seam
// The SDK's GXTexCoord2f32 out of line, as CameraCapture.cpp has it: the game's lines minus GX, which leaves none. It
// wrote into GX's write-gather FIFO, which the port does not have (include/dolphin/gx/GXVert.h). Its one caller,
// draw_textured_screen_quad, is a seam that hands its vertices to the screen's seam
// (override/draw_textured_screen_quad.cpp), so nothing calls it.
#include "preburst_seam.h"

static void write_tex_coord(f32 s, f32 t) {}
