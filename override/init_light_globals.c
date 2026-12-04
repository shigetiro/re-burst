// sonar-override: psov3 .text:0x803DECFC seam
// The lights' globals: the game's lines, light 0's distance attenuation written into the game's light object by
// the lights' seam (seam/lights.c), as GXInitLightAttnK writes it.
#include "preburst_seam.h"

void init_light_globals(s32 unused_a, s32 unused_b) {
    model_render_flags = 0;
    chunk_polygon_flags_and_mask = -1;
    chunk_polygon_flags_or_mask = 0;
    model_material_color.a = 255.0f;
    model_material_color.r = 0.0f;
    model_material_color.g = 0.0f;
    model_material_color.b = 0.0f;
    gx_chan_ctrl_light_mask = 0;
    light_position_distance = 100000000.0f;
    preburst_light_attenuation(gx_light_objects, 1.0f, 0.0f, 0.0f);
    reset_scene_fog();
}
