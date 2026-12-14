// sonar-override: psov3 .text:0x80133800 seam
// The scene's directional light: the game's lines, light 0's spot and distance attenuation (both off: a cutoff over 90
// and function 0) written into its object by the lights' seam (seam/lights.c), as GXInitLightSpot and
// GXInitLightDistAttn write them, then loaded.
#include "preburst_seam.h"

void TSceneDirectionalLight::render() {
    Vec v;
    rotate_vector_by_matrix(0, &scene_light_state.direction, &scene_light_state.view_direction);
    v.x = scene_light_state.view_direction.x;
    v.y = scene_light_state.view_direction.y;
    v.z = scene_light_state.view_direction.z;
    f32 length = vector_length(&v);
    if (length) {
        normalize_vector(&v);
    }
    scene_light_state.view_direction.x = v.x;
    scene_light_state.view_direction.y = v.y;
    scene_light_state.view_direction.z = v.z;
    submit_light0(0, 1);
    submit_scene_light_direction();
    set_scene_light_diffuse();
    update_stub();
    preburst_light_spot(gx_light_objects, 180.0f, GX_SP_FLAT);
    preburst_light_distance(gx_light_objects, 100000000.0f, 0.9f, GX_DA_OFF);
    load_gx_light_slot(0);
}
