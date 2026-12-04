// sonar-override: psov3 .text:0x803DF464 seam
// A distant light: the game's lines, light 0's far position or another light's direction written into the game's
// light object by the lights' seam (seam/lights.c), as GXInitLightPos and GXInitLightDir write them.
#include "preburst_seam.h"

void init_distant_light(s32 light, f32 x, f32 y, f32 z) {
    assert_light_id(light);
    if (light == 0) {
        preburst_light_position(&gx_light_objects[light], light_position_distance * -x, light_position_distance * -y,
                                light_position_distance * -z);
    } else {
        preburst_light_direction(&gx_light_objects[light], x, y, z);
    }
}
