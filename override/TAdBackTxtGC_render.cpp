// sonar-override: psov3 .text:0x8029BAC8 seam
// The menus' scrolling code text over TAdBackGC, marked as a feathered backdrop (seam/screen.c, preburst_draw_kind):
// kept at the frame's height in the display's middle regardless of UI scale, and mirrored at 1:1 resolution with
// smooth cosine alpha feathering across a wider display's wings.
#include "preburst_seam.h"

void TAdBackTxtGC::render() {
    if (render_direct == 0) {
        if (defer_render() != 0) {
            return;
        }
        set_depth_buffer_settings_2();
    } else if (TMainTask::get_render_pass() == 1) {
        return;
    }
    const int32_t kind_was = preburst_draw_kind(PREBURST_KIND_BACKDROP_FEATHERED);
    set_color_blending_mode(0, 8);
    set_color_blending_mode(1, 10);
    draw_character_background_frame(frame / 3, -1);
    preburst_draw_kind(kind_was);
    set_color_blending_mode(0, 8);
    set_color_blending_mode(1, 6);
    if (render_direct == 0) {
        restore_saved_depth_alpha_state();
    }
}
