// sonar-override: psov3 .text:0x80084840 seam
// The SDK's GXPosition3f32 out of line, as CameraCapture.cpp has it: the game's lines minus GX, which leaves none. It
// wrote into GX's write-gather FIFO, which the port does not have (include/dolphin/gx/GXVert.h). Its one caller,
// draw_textured_screen_quad, is a seam that hands its vertices to the screen's seam
// (override/draw_textured_screen_quad.cpp), so nothing calls it.
#include "preburst_seam.h"

static void write_position(f32 x, f32 y, f32 z) {}
