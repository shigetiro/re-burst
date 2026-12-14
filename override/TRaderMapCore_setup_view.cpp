// sonar-override: psov3 .text:0x801FA964 seam
// The full screen's view after the radar's map: the game's lines, the scissor box offset recorded for the draws
// (seam/screen.c). Nothing retires it: it is the draws' seam.
#include "preburst_seam.h"

void TRaderMapCore::setup_view(radar_view_mode_id mode) {
    preburst_draw_scissor_offset(0, 0);
    set_screen_center(320.0f, 240.0f);
    camera_ctrl_instance->setup_default_view(0);
    set_view_scissor(0, &radar_map_view_scissor_table[mode]);
    TObjLight::apply_distant_light();
    end_effect_render();
}
