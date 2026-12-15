// sonar-override: psov3 .text:0x8024CA5C seam
// The windows of each viewport, every one the game opens in play, the HUD's and the in-game menus': the game's lines,
// its viewport's windows drawn by the one rule of seam/windows.cpp (preburst_windows_render), so on a display of
// another shape than the console's frame each block of touching windows keeps to the edge or corner it rests at and a
// menu moves as one, at the HUD's scale. The menu's backdrop, the strips that reach from the frame's edges to the scene
// the menu moves to its side, is drawn by seam/windows.cpp too (preburst_windows_backdrop): stretched across the
// display, as the moved scene's view is (seam/view.c), its inner edges where the windows beside them stand, so the
// windows, the strips and the scene meet on any display at any UI scale. The title's windows, in the main window root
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
        preburst_draw_anchor(PREBURST_ANCHOR_STRETCH);
        draw_viewport_fill(viewport_index);
        preburst_draw_anchor(0);
        TCameraCtrl::restore_full_screen_view();
        preburst_windows_backdrop(viewport_index);
        preburst_windows_render_viewport(viewport_index, get_viewport_window_root(viewport_index));
        TCameraCtrl::restore_saved_view();
        end_effect_render();
    }
}
