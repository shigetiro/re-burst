// sonar-override: psov3 .text:0x8019DEF8 enhancement
// TObjWarpBossMulti's draw, whose far test for a gate to floor 14 asks the draw distance's seam
// (seam/preburst_seam.h, The draw distance): the game hides that gate farther than 400 from the camera across the
// ground, 160000 squared, and the drawing draws it as far as sonar.video.draw_distance reaches
// (preburst_distance_within). Other gates take TObjBase's view test, which asks the seam itself.
// No class fix exists for it: the distance test is open-coded here, and the distance helper and the camera's
// position it reads also serve the near hides, fades and detail tests, so no shared callee carries the far limit;
// the class's one decision is the seam's.
// With the setting at its default the seam answers 0 and every line is the game's. Nothing in the decompilation
// retires it: the hook is the port's enhancement.
#include "preburst_seam.h"

void TObjWarpBossMulti::render() {
    f32 distance;
    if (dest_floor == 14) {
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
    set_texture_list(model_handle);
    draw_ginja_object(base_model);
    begin_effect_render();
    set_texture_list(effect_textures);
    switch (state) {
    case STATE_WAIT_FLOOR_SWITCH:
        draw_ginja_model_with_motion(confirmation_model, motion, frame);
        break;
    case STATE_USABLE:
        draw_ginja_model_with_motion(warp_model, bml_motion, frame);
        break;
    }
    end_effect_render();
    pop_matrix();
}
