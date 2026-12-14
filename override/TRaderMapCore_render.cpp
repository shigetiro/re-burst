// sonar-override: psov3 .text:0x801FAC78 seam
// The radar, a 3D view that belongs to the HUD: the game's lines, its backdrop, its map's view and its compass
// anchored by its box, the one draw_backdrop draws for the mode (radar_backdrop_origin and radar_backdrop_size), which
// the map's view is centered in (radar_map_view_rect_table) and scissored to (radar_map_view_scissor_table), through
// preburst_draw_anchor_window (seam/screen.c): the 2D keeps to the box's corner or edge, and the map's view is tied to
// the box (seam/view.c, sonarlib's sl_view_tie_to_rect), so on any display and at any sonar.video.ui_scale the radar
// sits in the HUD's corner at the HUD's size. Nothing retires it: it is the radar's seam.
#include "preburst_seam.h"

void TRaderMapCore::render() {
    if (floor_map_resource != NULL) {
        if (is_render_admitted(view_mode) == 0) {
            lbl_805D5F2C = 0;
            radar_marker_count = 0;
            return;
        }
        if (view_mode >= 0 && view_mode < 3) {
            preburst_draw_anchor_window(&radar_backdrop_origin[view_mode].x,
                                        &radar_backdrop_size[view_mode].x);
        }
        switch (view_mode) {
        case RADAR_VIEW_FOLLOW:
            draw_backdrop(this, view_mode);
            begin_map_view(view_mode);
            render_region_records(view_mode);
            draw_enemy_gate_markers();
            draw_player_markers();
            setup_view(view_mode);
            draw_compass(view_mode);
            break;
        case RADAR_VIEW_FREE_MAP:
            TCameraCtrl::restore_full_screen_view();
            draw_backdrop(this, view_mode);
            TCameraCtrl::restore_saved_view();
            begin_map_view(view_mode);
            render_region_records(view_mode);
            draw_enemy_gate_markers();
            draw_player_markers();
            setup_view(view_mode);
            TCameraCtrl::restore_full_screen_view();
            this->map_angle = 0;
            draw_compass(view_mode);
            TCameraCtrl::restore_saved_view();
            break;
        case RADAR_VIEW_SPLIT_SCREEN:
            draw_backdrop(this, view_mode);
            begin_map_view(view_mode);
            render_region_records(view_mode);
            draw_enemy_gate_markers();
            draw_player_markers();
            setup_view(view_mode);
            break;
        }
        preburst_draw_anchor(0);
        lbl_805D5F2C = 0;
        radar_marker_count = 0;
    }
}
