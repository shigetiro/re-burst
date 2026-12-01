// sonar-override: psov3 .text:0x800838C4 seam
// The receivers' end: the game's lines, and the extra stage render_projected_shadow_receiver handed to the Ginja
// draws' seam (seam/chunk.cpp) dropped with them. Nothing retires it: it is the receivers' seam.
#include "preburst_seam.h"

void TScene::apply_single_screen_state() {
    if (!is_split_screen() && is_shadow_pass_active()) {
        model_render_flags &= ~0x80000;
        set_ginja_post_tev_stage_count(0);
        set_ginja_post_texgen_count(0);
        preburst_ginja_post_clear();
    }
}
