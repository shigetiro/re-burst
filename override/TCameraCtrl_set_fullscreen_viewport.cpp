// sonar-override: psov3 .text:0x80068A68 seam
// The full screen's viewport: the game's lines, the split screen's tile ended for the scene's view (seam/view.c), its
// viewport and scissor recorded for the draws (seam/screen.c) and the viewport kept in GX's state as well, which
// GXGetViewportv reads.
#include "preburst_seam.h"

void TCameraCtrl::set_fullscreen_viewport() {
    preburst_view_tile(1, 0);
    TCameraCtrl::set_target_coords(0, 0);
    TCameraCtrl::set_target(0x280, 0x1E0);
    GXSetViewport(TCameraCtrl::viewport_x, TCameraCtrl::viewport_y, TCameraCtrl::viewport_width,
                  TCameraCtrl::viewport_height, 0.0f, 1.0f);
    preburst_draw_viewport(TCameraCtrl::viewport_x, TCameraCtrl::viewport_y, TCameraCtrl::viewport_width,
                           TCameraCtrl::viewport_height, 0.0f, 1.0f);
    preburst_draw_scissor(TCameraCtrl::viewport_x, TCameraCtrl::viewport_y, TCameraCtrl::viewport_width,
                          TCameraCtrl::viewport_height);
    preburst_draw_scissor_offset(0, 0);
}
