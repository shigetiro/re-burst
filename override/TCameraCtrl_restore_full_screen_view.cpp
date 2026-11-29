// sonar-override: psov3 .text:0x80069024 seam
// The full screen's view, restored: the game's lines, its scissor recorded for the draws (seam/screen.c).
#include "preburst_seam.h"

void TCameraCtrl::restore_full_screen_view() {
    if (is_split_screen() == 0) {
        TCameraCtrl::saved_view_params.copy_view_state(&TCameraCtrl::view_params);
        set_screen_center(320.0f, 240.0f);
        preburst_draw_scissor_offset(0, 0);
        preburst_draw_scissor(0, 0, 0x280, 0x1E0);
        TCameraCtrl::view_offset_active = 0;
    }
}
