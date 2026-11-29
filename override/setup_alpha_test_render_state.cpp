// sonar-override: psov3 .text:0x801418C4 seam
// The game's alpha-tested depth setting: the game's lines, the depth and alpha test recorded for the draws
// (seam/screen.c).
#include "preburst_seam.h"

void setup_alpha_test_render_state(s32 ref) {
    depth_buffer_settings.z_before_tex = 0;
    depth_buffer_settings.z_compare = 1;
    depth_buffer_settings.z_func = GX_LEQUAL;
    depth_buffer_settings.z_update = 1;
    depth_buffer_settings.alpha_ref = ref;
    preburst_draw_early_depth(GX_FALSE);
    preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_TRUE);
    preburst_draw_alpha_compare(GX_GREATER, ref, GX_AOP_AND, GX_ALWAYS, 0);
}
