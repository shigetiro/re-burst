// sonar-override: psov3 .text:0x800F9E18 seam
// The loads' frame, the game's lines, the particle tree's sprites marked as drawn over the scene (seam/screen.c,
// preburst_draw_kind): the game projects them itself, and in a stretched view whose projection widens as the scene's
// does they keep the places the game projected in the middle and reach further to the sides, so the floor's load's
// warp fills a display wider than the console's frame. They are marked unordered too (preburst_draw_unordered): the
// game rebuilds each sprite list every tick in an order of its own, and the warp's streaks blended with the last
// tick's streak of the same place in the list, an unrelated one, collapsed and strewn between the ticks.
#include "preburst_seam.h"

void run_frame() {
    TObject *fade_task;

    begin_gx_frame();
    set_lobby_state_byte_flag();
    tl_su->run_tasks();
    tl_camera->run_tasks();
    tl_07->run_tasks();
    tl_particle->run_tasks();
    fade_task = get_load_fade_task();
    if (fade_task != NULL && fade_task->all_parents_unqueued_for_destruction()) {
        tl_fade->run_tasks();
    }
    set_depth_buffer_settings_1();
    tl_su->render_nodes();
    tl_07->render_nodes();
    preburst_draw_kind(PREBURST_KIND_OVER_SCENE);
    preburst_draw_unordered(1);
    tl_particle->render_nodes();
    preburst_draw_unordered(0);
    preburst_draw_kind(0);
    fade_task = get_load_fade_task();
    if (fade_task != NULL && fade_task->all_parents_unqueued_for_destruction()) {
        tl_fade->render_nodes();
    }
    tl_su->debug_render();
    tl_su->debug_update();
    if (is_ready() != 0) {
        system_reset();
        lobby_frame_stub();
    }
    restore_saved_depth_alpha_state();
    if (static_cast<s8>(poll_reset_request()) != 0) {
        flag_pending_area_transfer();
    }
    draw_loading_compass();
    render_tick();
}
