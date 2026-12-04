// sonar-override: psov3 .text:0x803E2350 seam
// The screen's untextured setup: the game's lines without the vertex description and formats, which the screen's seam
// has no use for, its vertices being its own (preburst_screen_vertex, written by each draw's override). The one
// channel, the vertex color alone and no generator go to the draws' seam through the calls kept (setup_color_channels,
// set_tev_passclr, clear_tex_gens).
#include "preburst_seam.h"

void setup_color_vertex_format(void) {
    setup_color_channels(1);
    set_tev_passclr();
    clear_tex_gens();
}
