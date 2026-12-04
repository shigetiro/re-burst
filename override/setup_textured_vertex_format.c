// sonar-override: psov3 .text:0x803E23C8 seam
// The screen's textured setup: the game's lines without the vertex description and formats, which the screen's seam
// has no use for, its vertices being its own (preburst_screen_vertex, with their texture coordinates, written by each
// draw's override). The one channel, map 0's texture times the vertex color and one generator go to the draws' seam
// through the calls kept (setup_color_channels, set_tev_stage_mode, setup_tex_gen).
#include "preburst_seam.h"

void setup_textured_vertex_format(void) {
    setup_color_channels(1);
    set_tev_stage_mode(1);
    setup_tex_gen();
}
