// sonar-override: psov3 .text:0x80133F6C seam
// The scene's distant light: the game's lines, the direction written into light 0's object by the lights' seam
// (seam/lights.c), as GXInitLightDir writes it.
#include "preburst_seam.h"

void TObjLight::apply_distant_light() {
    set_light_ambient_color(scene_light_state.ambient, scene_light_state.ambient, scene_light_state.ambient);
    init_distant_light(0, scene_light_state.view_direction.x, scene_light_state.view_direction.y,
                       scene_light_state.view_direction.z);
    preburst_light_direction(gx_light_objects, scene_light_state.view_direction.x, scene_light_state.view_direction.y,
                             scene_light_state.view_direction.z);
    set_gx_light_color(0, scene_light_state.color.r, scene_light_state.color.g, scene_light_state.color.b);
    load_gx_light_slot(0);
}
