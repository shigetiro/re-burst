// sonar-override: psov3 .text:0x8029ACF8 seam
// The character creation's wall, the game's lines, its two gradient strips marked as the game's 2D whose content
// reaches the frame's edges (seam/screen.c, preburst_draw_kind), not its textured sprites: on a display wider than the
// console's frame the right strip, near-opaque to the frame's right edge, reaches the display's, and the left strip,
// which reaches neither edge, is placed as before.
#include "preburst_seam.h"

void TChCrEffWall::render() {
    ColorLineList args;
    s32 i;
    set_depth_buffer_settings_1();
    for (i = 0; i < ARRAY_COUNT(creation_effwall_sprite_position_table); i++) {
        draw_default_sprite(i + 10, &creation_effwall_sprite_position_table[i], -9935.0f);
    }
    for (i = 0; i < 2; i++) {
        draw_default_sprite(i + 10, &creation_effwall_sprite_size_table[i], -9935.0f);
    }
    TCameraCtrl::restore_full_screen_view();
    preburst_draw_kind(PREBURST_KIND_EDGES);
    args.colors = chcr_eff_wall_gradient_table;
    args.tex = 0;
    args.count = 4;
    args.verts = chcr_eff_wall_left_strip;
    args.draw_strip_swap_color(4, 6, -9934.0f);
    args.colors = chcr_eff_wall_right_gradient_table;
    args.verts = chcr_eff_wall_right_strip;
    args.draw_strip_swap_color(4, 6, -9934.0f);
    preburst_draw_kind(0);
    TCameraCtrl::restore_saved_view();
    restore_saved_depth_alpha_state();
}
