// sonar-override: psov3 .text:0x801419A8 seam
// One of the game's depth settings: the game's lines, the depth and alpha test recorded for the draws
// (seam/screen.c).
#include "preburst_seam.h"

void set_depth_buffer_settings_3() {
    depth_buffer_settings.alpha_compare = GX_ALWAYS;
    depth_buffer_settings.z_before_tex = 1;
    depth_buffer_settings.z_compare = 1;
    depth_buffer_settings.z_func = GX_LESS;
    depth_buffer_settings.z_update = 1;
    depth_buffer_settings.alpha_ref = 0xBF;
    preburst_draw_alpha_compare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
    preburst_draw_early_depth(GX_TRUE);
    preburst_draw_depth(GX_TRUE, GX_LESS, GX_TRUE);
    set_material_alpha_compare_reference(depth_buffer_settings.alpha_ref);
}
