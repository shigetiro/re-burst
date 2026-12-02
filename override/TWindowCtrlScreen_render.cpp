// sonar-override: psov3 .text:0x8024CA5C seam
// The windows of each viewport, every one the game opens in play, the HUD's and the in-game menus': the game's lines,
// its viewport's windows drawn by the one rule of seam/windows.cpp (preburst_windows_render), so on a display of
// another shape than the console's frame each block of touching windows keeps to the edge or corner it rests at and a
// menu moves as one. While the menu's backdrop is up (WindowControlState's backdrop_alpha, the frame the scene is moved
// inside) the windows grow no larger than the console's size, as the menu fills the frame's height, and the backdrop's
// strips, which reach from the frame's edges to the moved scene, are anchored SL_ANCHOR_STRETCH (seam/screen.c), as the
// moved scene's view is (seam/view.c), so the two meet on any display. The title's windows, in the main window root
// TWindowCtrlMain renders, stay centered, as do a viewport's outside the play session (the character maker's). Nothing
// retires it: it is the windows' seam.
#include "preburst_seam.h"

void TWindowCtrlScreen::render() {
    u16 viewport_index;
    if (is_window_display_enabled()) {
        viewport_index = (s32)TCameraCtrl::get_nth_view_player_id(TCameraCtrl::get_camera_no());
        set_default_alpha_blend();
        begin_effect_render();
        TWindowCtrlMain::instance->render_nodes();
        draw_viewport_fill(viewport_index);
        TCameraCtrl::restore_full_screen_view();
        preburst_draw_anchor(PREBURST_ANCHOR_STRETCH);
        draw_menu_backdrop_gradients(viewport_index);
        preburst_draw_anchor(0);
        preburst_windows_render(get_viewport_window_root(viewport_index),
                                get_window_control_state(viewport_index)->backdrop_alpha > 0.0f);
        TCameraCtrl::restore_saved_view();
        end_effect_render();
    }
}
