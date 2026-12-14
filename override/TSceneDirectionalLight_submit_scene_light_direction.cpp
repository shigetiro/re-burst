// sonar-override: psov3 .text:0x80133924 seam
// A scene light's direction: the game's lines, the direction written into light 0's object by the lights' seam
// (seam/lights.c), as GXInitLightDir writes it.
#include "preburst_seam.h"

void TSceneDirectionalLight::submit_scene_light_direction() {
    init_distant_light(0, scene_light_state.view_direction.x, scene_light_state.view_direction.y,
                       scene_light_state.view_direction.z);
    preburst_light_direction(gx_light_objects, scene_light_state.view_direction.x, scene_light_state.view_direction.y,
                             scene_light_state.view_direction.z);
}
