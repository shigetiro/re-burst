// sonar-override: psov3 .text:0x801E3F30 seam
// Writes three floats into GX's write-gather FIFO, which the port does not have (include/dolphin/gx/GXVert.h): the
// game's lines minus GX, which leaves none. Its callers, draw_color_lines, draw_line_list, draw_polygon_2d and
// draw_tri_fan_3d, are seams that hand their vertices to the screen's seam (override/), so nothing calls it.
#include "preburst_seam.h"

void gx_write_f32x3(f32 x, f32 y, f32 z) {}
