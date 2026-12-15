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
#include "online_split.h"
#include "preburst_seam.h"

void TWindowCtrlScreen::render() {
    u16 client_index;
    s32 viewport_slot;
    if (is_window_display_enabled()) {
        client_index = (u16)(s32)TCameraCtrl::get_nth_view_player_id(TCameraCtrl::get_camera_no());
        viewport_slot = (s32)client_index;
        if (online_split_is_in_game()) {
            viewport_slot = online_split_client_to_seat(client_index);
            if (viewport_slot < 0 || viewport_slot >= 4) {
                viewport_slot = TCameraCtrl::get_camera_no();
            }
        }
        set_default_alpha_blend();
        begin_effect_render();
        TWindowCtrlMain::instance->render_nodes();
        preburst_draw_anchor(PREBURST_ANCHOR_STRETCH);
        draw_viewport_fill(client_index);
        preburst_draw_anchor(0);
        TCameraCtrl::restore_full_screen_view();
        preburst_windows_backdrop(client_index);
        preburst_windows_render_viewport(viewport_slot, get_viewport_window_root(client_index));
        TCameraCtrl::restore_saved_view();
        end_effect_render();
    }
}
