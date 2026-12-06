// sonar-override: psov3 .text:0x8029A7B0 seam
// The menus' background, behind the options, the character select, the game mode's and the episode's, the agreement
// and the memory card's messages, marked as a backdrop (seam/screen.c, preburst_draw_kind): kept at the frame's height
// in the display's middle, not at the UI scale. Its flat polygon fills a wider display's sides by its edges
// (PREBURST_KIND_BACKDROP_HELD), and the additive grid/code tunnel over it mirrors at 1:1 resolution with smooth
// cosine feathering into the gradient base (PREBURST_KIND_BACKDROP_FEATHERED) so there is no tiling seam.
#include "preburst_seam.h"

void TAdBackGC::render() {
    int32_t kind_was;
    if (render_direct == 0) {
        if (defer_render() == 0) {
            set_depth_buffer_settings_2();
            goto draw;
        }
    } else if (TMainTask::get_render_pass() != 1) {
draw:
        kind_was = preburst_draw_kind(PREBURST_KIND_BACKDROP_HELD);
        draw_backdrop();
        set_color_blending_mode(0, 8);
        set_color_blending_mode(1, 10);
        preburst_draw_kind(PREBURST_KIND_BACKDROP_FEATHERED);
        draw_title_background_layer(&chr_select_ad_pic_2_texture_descriptor, 0, -1, m_depth);
        preburst_draw_kind(kind_was);
        set_color_blending_mode(0, 8);
        set_color_blending_mode(1, 6);
        if (render_direct == 0) {
            restore_saved_depth_alpha_state();
        }
    }
}
