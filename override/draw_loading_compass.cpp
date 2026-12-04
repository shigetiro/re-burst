// sonar-override: psov3 .text:0x803382E4 seam
// The loading compass in the frame's bottom right corner, the game's lines, its draws anchored RIGHT and BOTTOM
// (seam/screen.c, preburst_draw_anchor): on a display wider than the console's frame it keeps to the display's corner.
#include "preburst_seam.h"

void draw_loading_compass(void) {
    f32 alpha;

    if (lobby_request_flags & 2) {
        loading_compass_sprite.ang += ANGLE_DEGREES(2);
        alpha = FUSED_ADD_DIV(0.5f, 1.0f + cos_table_lookup(loading_compass_sprite.ang), 4.0f);
        set_perspective_projection_from_fov(ANGLE_DEGREES(75), 1.1333334f, 1.0f, 21000.0f);
        set_depth_buffer_settings_2();
        begin_effect_render();
        TCameraCtrl::restore_full_screen_view();
        preburst_draw_anchor(PREBURST_ANCHOR_RIGHT | PREBURST_ANCHOR_BOTTOM);
        set_default_alpha_blend();
        set_texture_list(&loading_texture_list);
        set_texture_num(0);
        begin_screen_textured_draw(0);
        draw_projected_textured_strip(loading_image_left, 4);
        end_screen_textured_draw();
        set_texture_num(1);
        begin_screen_textured_draw(0);
        draw_projected_textured_strip(loading_image_right, 4);
        end_screen_textured_draw();
        set_additive_blend();
        draw_compass_sprite(&loading_compass_sprite, 2, ((u32)(255.0f * alpha) << 24) | 0xFFFFFF, 0x21, 0.5f);
        preburst_draw_anchor(0);
        set_default_alpha_blend();
        TCameraCtrl::restore_saved_view();
        end_effect_render();
        restore_saved_depth_alpha_state();
    }
}
