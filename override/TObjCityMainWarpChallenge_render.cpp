// sonar-override: psov3 .text:0x80187930 enhancement
// TObjCityMainWarpChallenge's draw, whose far test for a gate to floor 14 asks the draw distance's seam
// (seam/preburst_seam.h, The draw distance): the game hides that gate farther than 400 from the camera across the
// ground, 160000 squared, and the drawing draws it as far as sonar.video.draw_distance reaches
// (preburst_distance_within). Other gates take TObjBase's view test, which asks the seam itself.
// No class fix exists for it: the distance test is open-coded here, and the distance helper and the camera's
// position it reads also serve the near hides, fades and detail tests, so no shared callee carries the far limit;
// the class's one decision is the seam's.
// With the setting at its default the seam answers 0 and every line is the game's. Nothing in the decompilation
// retires it: the hook is the port's enhancement.
#include "preburst_seam.h"

void TObjCityMainWarpChallenge::render() {
    f32 distance;
    if (dest_floor == 0xE) {
        distance = xz_distance_squared(&camera_ctrl_instance->pos, &this->position);
        if (distance > 160000.0f && !preburst_distance_within(this, distance, 160000.0f, 1)) {
            return;
        }
    } else if (update_object_view_visibility(400.0f, 40.0f) == 0) {
        return;
    }
    set_texture_list(city_common_texture_list);
    push_matrix();
    post_translate_matrix(&this->position.x);
    rotate_matrix_y(0, this->rotation.y);
    draw_ginja_object(city_common_model_archive->models[12].model);
    begin_effect_render();
    draw_ginja_model_with_motion(city_common_model_archive->models[0].model, city_common_model_archive->motions[5].motion, (f32)frame);
    end_effect_render();
    pop_matrix();
}
