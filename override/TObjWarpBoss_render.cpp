// sonar-override: psov3 .text:0x8019F358 enhancement
// TObjWarpBoss's draw, whose far test for a gate to floor 14 asks the draw distance's seam
// (seam/preburst_seam.h, The draw distance): the game hides that gate farther than 400 from the camera across the
// ground, 160000 squared, and the drawing draws it as far as sonar.video.draw_distance reaches
// (preburst_distance_within). Other gates take TObjBase's view test, which asks the seam itself.
// No class fix exists for it: the distance test is open-coded here, and the distance helper and the camera's
// position it reads also serve the near hides, fades and detail tests, so no shared callee carries the far limit;
// the class's one decision is the seam's.
// With the setting at its default the seam answers 0 and every line is the game's. Nothing in the decompilation
// retires it: the hook is the port's enhancement.
#include "preburst_seam.h"

void TObjWarpBoss::render() {
    f32 distance;
    if (dest_floor == 0xE) {
        distance = xz_distance_squared(&camera_ctrl_instance->pos, &position);
        if (distance > 160000.0f && !preburst_distance_within(this, distance, 160000.0f, 1)) {
            return;
        }
    } else if (update_object_view_visibility(400.0f, 40.0f) == 0) {
        return;
    }
    push_matrix();
    post_translate_matrix(&position.x);
    rotate_matrix_y(NULL, rotation.y);
    set_texture_list(boss_warp_base_textures);
    draw_ginja_object(boss_warp_base_model);
    if (model != NULL) {
        begin_effect_render();
        set_texture_list(boss_warp_effect_textures);
        draw_ginja_model_with_motion(model, motion, frame);
        end_effect_render();
    }
    pop_matrix();
}
