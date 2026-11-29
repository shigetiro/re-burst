// sonar-override: psov3 .text:0x80068EF0 seam
// The saved view, restored: the game's lines, its scissor offset recorded for the draws (seam/screen.c).
#include "preburst_seam.h"

void TCameraCtrl::restore_saved_view() {
    f32 offset_x;
    f32 offset_y;
    if (is_split_screen() == 0) {
        TCameraCtrl::view_params.copy_view_state(&TCameraCtrl::saved_view_params);
        offset_x = -(TCameraCtrl::view_params.screen.projection.center_x - 320.0f);
        offset_y = -(TCameraCtrl::view_params.screen.projection.center_y - 240.0f);
        if (0.0f == offset_x && 0.0f == offset_y) {
            TCameraCtrl::view_offset_active = 0;
        } else {
            TCameraCtrl::view_offset_active = 1;
        }
        preburst_draw_scissor_offset((s32)offset_x, (s32)offset_y);
        set_screen_center(TCameraCtrl::view_params.screen.projection.center_x, TCameraCtrl::view_params.screen.projection.center_y);
        if (camera_ctrl_instance != NULL) {
            set_perspective_projection_from_fov(camera_ctrl_instance->fov, 1.1333334f, 1.0f, 21000.0f);
        }
    }
}
