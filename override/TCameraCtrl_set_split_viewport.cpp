// sonar-override: psov3 .text:0x80068B34 seam
// A split screen's tile: the game's lines, the tile handed to the scene's view (seam/view.c) and its viewport, scissor
// and scissor offset recorded for the draws (seam/screen.c). The scene's view takes the offset off the rectangles, so
// each tile's view carries its tile.
#include "preburst_seam.h"

void TCameraCtrl::set_split_viewport(s32 views, s32 view) {
    preburst_view_tile(views, view);
    switch (views) {
    case 1:
        set_fullscreen_viewport();
        break;
    case 2:
        set_target_coords(0, 0);
        set_target(640, 240);
        preburst_draw_viewport(0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f);
        if (view == 0) {
            preburst_draw_scissor(0, 106, 640, 240);
            preburst_draw_scissor_offset(0, 106);
        } else {
            preburst_draw_scissor(0, 116, 640, 240);
            preburst_draw_scissor_offset(0, -124);
        }
        break;
    case 3:
        if (view != 2) {
            set_target_coords(320.0f * (f32)(view % 2), 240.0f * (f32)(view / 2));
            set_target(320, 240);
        } else {
            set_target_coords(160, 240);
            set_target(320, 240);
        }
        preburst_draw_viewport(viewport_x, viewport_y, viewport_width, viewport_height, 0.0f, 1.0f);
        preburst_draw_scissor(viewport_x, viewport_y, viewport_width, viewport_height);
        preburst_draw_scissor_offset(0, 0);
        break;
    case 4:
        set_target_coords(320.0f * (f32)(view % 2), 240.0f * (f32)(view / 2));
        set_target(320, 240);
        preburst_draw_viewport(viewport_x, viewport_y, viewport_width, viewport_height, 0.0f, 1.0f);
        preburst_draw_scissor(viewport_x, viewport_y, viewport_width, viewport_height);
        preburst_draw_scissor_offset(0, 0);
        break;
    default:
        set_fullscreen_viewport();
        break;
    }
}
