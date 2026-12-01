// sonar-override: psov3 .text:0x802AF83C enhancement
// The footprints' draw, whose test of the camera's distance asks the draw distance's seam (seam/preburst_seam.h, The
// draw distance): the game draws a footprint within 150 of the camera across the ground, 22500 squared, as it does
// the corpse marks (TDeadSpot_render.cpp), and the drawing as far as sonar.video.draw_distance reaches
// (preburst_distance_within).
// No class fix exists for it: the distance test is open-coded here, and the distance helper and the camera's
// position it reads also serve the near hides, fades and detail tests, so no shared callee carries the far limit;
// the class's one decision is the seam's.
// With the setting at its default the seam answers 0 and every line is the game's. Nothing in the decompilation
// retires it: the hook is the port's enhancement.
#include "preburst_seam.h"

void TPlayerFootStamp::render() {
    f32 distance;
    if ((distance = horizontal_distance_squared(&position, (const Vec *)&camera_ctrl_instance->pos.x)) < 22500.0f ||
        preburst_distance_within(this, distance, 22500.0f, 1)) {
        saved_model_render_flags = model_render_flags;
        set_default_alpha_blend();
        set_texture_list(player_footstamp_texture_gvm_handle);
        set_texture_num(texture);
        set_depth_buffer_settings_1();
        draw_particle_strip(verts, 4, 1);
        restore_saved_depth_alpha_state();
        model_render_flags = saved_model_render_flags;
    }
}
