// sonar-override: psov3 .text:0x80068B34 seam
// A split screen's tile: the game's lines, the tile handed to the scene's view (seam/view.c) and its viewport, scissor
// and scissor offset recorded for the draws (seam/screen.c), and the viewport kept in GX's state as well, which
// GXGetViewportv reads. The scene's view takes the offset off the rectangles, so each tile's view carries its tile.
#include "preburst_seam.h"

void TCameraCtrl::set_split_viewport(s32 views, s32 view) {
    preburst_view_tile(views, view);
    switch (views) {
    case 1:
        TCameraCtrl::set_fullscreen_viewport();
        break;
    case 2:
        TCameraCtrl::set_target_coords(0, 0);
        TCameraCtrl::set_target(0x280, 0xF0);
        GXSetViewport(0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f);
        preburst_draw_viewport(0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f);
        if (view == 0) {
            preburst_draw_scissor(0, 0x6A, 0x280, 0xF0);
            preburst_draw_scissor_offset(0, 0x6A);
        } else {
            preburst_draw_scissor(0, 0x74, 0x280, 0xF0);
            preburst_draw_scissor_offset(0, -0x7C);
        }
        break;
    case 3:
        if (view != 2) {
            TCameraCtrl::set_target_coords(320.0f * (f32)(view % 2), 240.0f * (f32)(view / 2));
            TCameraCtrl::set_target(0x140, 0xF0);
        } else {
            TCameraCtrl::set_target_coords(0xA0, 0xF0);
            TCameraCtrl::set_target(0x140, 0xF0);
        }
        GXSetViewport(TCameraCtrl::viewport_x, TCameraCtrl::viewport_y, TCameraCtrl::viewport_width, TCameraCtrl::viewport_height, 0.0f, 1.0f);
        preburst_draw_viewport(TCameraCtrl::viewport_x, TCameraCtrl::viewport_y, TCameraCtrl::viewport_width, TCameraCtrl::viewport_height, 0.0f, 1.0f);
        preburst_draw_scissor(TCameraCtrl::viewport_x, TCameraCtrl::viewport_y, TCameraCtrl::viewport_width, TCameraCtrl::viewport_height);
        break;
    case 4:
        TCameraCtrl::set_target_coords(320.0f * (f32)(view % 2), 240.0f * (f32)(view / 2));
        TCameraCtrl::set_target(0x140, 0xF0);
        GXSetViewport(TCameraCtrl::viewport_x, TCameraCtrl::viewport_y, TCameraCtrl::viewport_width, TCameraCtrl::viewport_height, 0.0f, 1.0f);
        preburst_draw_viewport(TCameraCtrl::viewport_x, TCameraCtrl::viewport_y, TCameraCtrl::viewport_width, TCameraCtrl::viewport_height, 0.0f, 1.0f);
        preburst_draw_scissor(TCameraCtrl::viewport_x, TCameraCtrl::viewport_y, TCameraCtrl::viewport_width, TCameraCtrl::viewport_height);
        break;
    default:
        TCameraCtrl::set_fullscreen_viewport();
        break;
    }
}
