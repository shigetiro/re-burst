// sonar-override: psov3 .text:0x80068A68 seam
// The full screen's viewport: the game's lines, the split screen's tile ended for the scene's view (seam/view.c), its
// viewport and scissor recorded for the draws (seam/screen.c).
#include "preburst_seam.h"

void TCameraCtrl::set_fullscreen_viewport() {
    preburst_view_tile(1, 0);
    set_target_coords(0, 0);
    set_target(640, 480);
    preburst_draw_viewport(viewport_x, viewport_y, viewport_width, viewport_height, 0.0f, 1.0f);
    preburst_draw_scissor(viewport_x, viewport_y, viewport_width, viewport_height);
    preburst_draw_scissor_offset(0, 0);
}
