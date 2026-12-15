// sonar-override: psov3 .text:0x8036DB54 seam
// The 3-player split-screen background and tile cutouts: the game's lines, its 64x64 tiled background and scanline
// sweep repeated across a wider display (PREBURST_KIND_BACKDROP_REPEATED) so the gutters beside player 3 stay sharp
// and unstretched, and its black tile cutouts stretched (PREBURST_ANCHOR_STRETCH) so player 3's bottom-center cutout
// meets player 3's stretched split-screen tile on 4:3, 16:9, and 21:9. Nothing retires it: it is the 3P backdrop seam.
#include "preburst_seam.h"

void draw_split_screen_hud() {
    s32 frame;
    if (bg_multi_textures != NULL) {
        set_depth_buffer_settings_2();
        set_default_alpha_blend();
        begin_effect_render();
        TCameraCtrl::restore_full_screen_view();
        const int32_t kind_was = preburst_draw_kind(PREBURST_KIND_BACKDROP_REPEATED);
        draw_bottom_bar();
        draw_scanline_sweep();
        draw_tiled_background();
        preburst_draw_kind(kind_was);
        preburst_draw_anchor(PREBURST_ANCHOR_STRETCH);
        draw_split_screen_dividers();
        preburst_draw_anchor(0);
        TCameraCtrl::restore_saved_view();
        end_effect_render();
        restore_saved_depth_alpha_state();
        frame = split_screen_hud_animation_frame;
        split_screen_hud_animation_frame = frame + 1;
        if (frame > 1800) {
            split_screen_hud_animation_frame = 0;
        }
    }
}
