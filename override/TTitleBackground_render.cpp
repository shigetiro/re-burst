// sonar-override: psov3 .text:0x80336D0C seam
// The title's background, marked as a backdrop (seam/screen.c, preburst_draw_kind): kept at the frame's height in the
// display's middle, not at the UI scale. Its art is one picture, the game's name and its notices on lines of code, so
// on a wider display its wings mirror at 1:1 resolution with smooth cosine atmospheric vignetting into darkness
// (PREBURST_KIND_BACKDROP_BLENDED) — no stretching, no edge-smear stripes, and no duplicated center emblem on
// ultrawide. The pulse, the emblem's layer and the rings stay on the art where the game puts them
// (PREBURST_KIND_BACKDROP), since the emblem must show once and the rings turn about it.
#include "preburst_seam.h"

void TTitleBackground::render() {
    if (TMainTask::get_render_pass() != 0) {
        begin_effect_render();
        TCameraCtrl::restore_full_screen_view();
        const int32_t kind_was = preburst_draw_kind(PREBURST_KIND_BACKDROP_BLENDED);
        render_logo_with_default(get_title_texture_list(), 13, -1, -150.0f);
        preburst_draw_kind(PREBURST_KIND_BACKDROP);
        draw_title_background_pulse(-140.0f, frame);
        draw_title_background_layer(get_title_texture_list(), 3, -1, -130.0f);
        draw_title_rings(-120.0f, frame);
        preburst_draw_kind(kind_was);
        TCameraCtrl::restore_saved_view();
        end_effect_render();
    }
}
