// sonar-override: psov3 .text:0x803E2468 seam
// The screen's color channels: GXSetNumChans and GXSetChanCtrl set channel 0, and channel 1 at a count of 2, to the
// vertex color unlit. That is the one channel state the screen's draws are drawn in (seam/screen.c: the vertex color
// alone, from GXInit's on), so no call is left. Both callers pass 1 (setup_color_vertex_format,
// setup_textured_vertex_format); the second channel a count of 2 would set is read by set_tev_stage_mode(2) alone,
// which no caller makes.
#include "preburst_seam.h"

void setup_color_channels(int count) { (void)count; }
