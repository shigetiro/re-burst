// sonar-override: psov3 .text:0x801FAC78 seam
// The radar, a 3D view that belongs to the HUD: the game's lines, its backdrop, its map's view and its compass
// anchored by its box, the one draw_backdrop draws for the mode (radar_backdrop_origin and radar_backdrop_size), which
// the map's view is centered in (radar_map_view_rect_table) and scissored to (radar_map_view_scissor_table), through
// preburst_draw_anchor_window (seam/screen.c): the 2D keeps to the box's corner or edge, and the map's view is tied to
// the box (seam/view.c, sonarlib's sl_view_tie_to_rect), so on any display and at any sonar.video.ui_scale the radar
// sits in the HUD's corner at the HUD's size. Nothing retires it: it is the radar's seam.
#include "preburst_seam.h"

void TRaderMapCore::render() {
    if (TRaderMapCore::floor_map_resource != NULL) {
        if (is_render_admitted(TRaderMapCore::view_mode) == 0) {
            lbl_805D5F2C = 0;
            radar_marker_count = 0;
            return;
        }
        if (TRaderMapCore::view_mode >= 0 && TRaderMapCore::view_mode < 3) {
            preburst_draw_anchor_window(&radar_backdrop_origin[TRaderMapCore::view_mode].x,
                                        &radar_backdrop_size[TRaderMapCore::view_mode].x);
        }
        switch (TRaderMapCore::view_mode) {
        case 0:
            draw_backdrop(this, TRaderMapCore::view_mode);
            begin_map_view(TRaderMapCore::view_mode);
            render_region_records(TRaderMapCore::view_mode);
            draw_enemy_gate_markers();
            draw_player_markers();
            setup_view(TRaderMapCore::view_mode);
            draw_compass(TRaderMapCore::view_mode);
            break;
        case 1:
            TCameraCtrl::restore_full_screen_view();
            draw_backdrop(this, TRaderMapCore::view_mode);
            TCameraCtrl::restore_saved_view();
            begin_map_view(TRaderMapCore::view_mode);
            render_region_records(TRaderMapCore::view_mode);
            draw_enemy_gate_markers();
            draw_player_markers();
            setup_view(TRaderMapCore::view_mode);
            TCameraCtrl::restore_full_screen_view();
            this->map_angle = 0;
            draw_compass(TRaderMapCore::view_mode);
            TCameraCtrl::restore_saved_view();
            break;
        case 2:
            draw_backdrop(this, TRaderMapCore::view_mode);
            begin_map_view(TRaderMapCore::view_mode);
            render_region_records(TRaderMapCore::view_mode);
            draw_enemy_gate_markers();
            draw_player_markers();
            setup_view(TRaderMapCore::view_mode);
            break;
        }
        preburst_draw_anchor(0);
        lbl_805D5F2C = 0;
        radar_marker_count = 0;
    }
}
