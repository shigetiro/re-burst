// sonar-override: psov3 .text:0x803E2010 seam
// The scene's fog: the game's lines, the fog handed to the fog's seam (seam/lights.c), whose registers are GXSetFog's.
#include "preburst_seam.h"

void apply_scene_fog(void) {
    s32 type;
    if (scene_fog_enable_flag != 0) {
        type = scene_fog_type;
    } else {
        type = GX_FOG_NONE;
    }
    preburst_fog_set((u32)type, scene_fog_start_distance, scene_fog_end_distance, scene_projection_state.near_z,
                     scene_projection_state.far_z, scene_fog_color.r, scene_fog_color.g, scene_fog_color.b);
}
