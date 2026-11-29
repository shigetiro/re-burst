// sonar-override: psov3 .text:0x80141860 seam
// One of the game's depth settings: the game's lines, the depth recorded for the draws (seam/screen.c).
#include "preburst_seam.h"

void set_depth_buffer_settings_2() {
    depth_buffer_settings.z_before_tex = 0;
    depth_buffer_settings.z_compare = 1;
    depth_buffer_settings.z_func = GX_ALWAYS;
    depth_buffer_settings.z_update = 0;
    depth_buffer_settings.alpha_ref = 0;
    preburst_draw_early_depth(GX_FALSE);
    preburst_draw_depth(GX_TRUE, GX_ALWAYS, GX_FALSE);
    set_material_alpha_compare_reference(0);
}
