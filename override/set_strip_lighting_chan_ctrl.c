// sonar-override: psov3 .text:0x803E3A6C seam
// A chunk strip's channel 0: lit by the lights of gx_chan_ctrl_light_mask unless the strip ignores light (flag 1) or
// the chunk has vertex colors, with the material color from the vertices or the register. No draw on the seams reads
// GX's channel controls: the chunk and Ginja draws on the Ninja kit light each strip by its compiled flags and the
// light mask at the draw (seam/chunk.cpp), and the screen's draws take the vertex color unlit. The strips that call
// this are left undrawn (preburst_draw_left), so nothing goes to a seam.
#include "preburst_seam.h"

void set_strip_lighting_chan_ctrl(u32 flags) { (void)flags; }
