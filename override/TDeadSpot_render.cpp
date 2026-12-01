// sonar-override: psov3 .text:0x800D8188 enhancement
// The corpse marks' draw (blood where an enemy fell), whose test of the camera's distance asks the draw distance's
// seam (seam/preburst_seam.h, The draw distance): the game draws a mark within 150 of the camera across the ground,
// 22500 squared, and the drawing as far as sonar.video.draw_distance reaches (preburst_distance_within). The tests
// are the game's, in its order. With the setting at its default the seam answers 0 and every line is the game's.
// Nothing in the decompilation retires it: the hook is the port's enhancement.
#include "preburst_seam.h"

void TDeadSpot::render() {
    f32 distance;
    if ((TMainTask::get_render_pass() != 1) && (scale > 0.0f) &&
        ((distance = horizontal_distance_squared(&center, &camera_ctrl_instance->pos)) < 22500.0f ||
         preburst_distance_within(this, distance, 22500.0f, 1))) {
        saved_model_render_flags = model_render_flags;
        set_default_alpha_blend();
        setup_alpha_test_render_state(0x8F);
        set_texture_list(texture);
        set_texture_num(selector);
        draw_particle_strip(verts, 4, 1);
        restore_saved_depth_alpha_state();
        model_render_flags = saved_model_render_flags;
    }
}
