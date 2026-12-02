// sonar-override: psov3 .text:0x80229AF0 seam
// The game's particle pass, the game's lines, the particle tree's sprites marked as drawn over the scene
// (seam/screen.c, preburst_draw_kind) and unordered (preburst_draw_unordered), as the loads' frame marks them
// (override/run_frame.cpp): the title's sparkles, and in the field the sprites over the scene, which the game lists
// anew each tick. The particles' models, tl_particlemodel, are the scene's draws.
#include "preburst_seam.h"

void TMainTask::render_particle_effects() {
    set_depth_buffer_settings_1();
    set_draw_list_mask(1);
    save_depth_buffer_settings();

    preburst_draw_kind(PREBURST_KIND_OVER_SCENE);
    preburst_draw_unordered(1);
    tl_particle->render_nodes();
    preburst_draw_unordered(0);
    preburst_draw_kind(0);
    tl_particlemodel->render_nodes();

    restore_depth_buffer_settings();
}
