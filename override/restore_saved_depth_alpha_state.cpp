// sonar-override: psov3 .text:0x80141A30 seam
// The scene's saved depth and alpha test, restored: the game's lines, recorded for the draws (seam/screen.c).
#include "preburst_seam.h"

void restore_saved_depth_alpha_state(void) {
    depth_buffer_settings.copy(&saved_depth_alpha_scene_state);
    preburst_draw_alpha_compare((GXCompare)depth_buffer_settings.alpha_compare, 0, GX_AOP_AND, GX_ALWAYS, 0);
    preburst_draw_early_depth(depth_buffer_settings.z_before_tex);
    preburst_draw_depth(depth_buffer_settings.z_compare, (GXCompare)depth_buffer_settings.z_func,
                        depth_buffer_settings.z_update);
    set_material_alpha_compare_reference(depth_buffer_settings.alpha_ref);
}
