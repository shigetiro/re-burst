// sonar-override: psov3 .text:0x801A4610 change
// Online split-screen: release split-screen 3P background textures, restore fullscreen viewport, and tear down
// companion sessions cleanly when leaving the online lobby scene.
#include "online_split.h"
#include "pso/ui/window/TWindowSubStatusDisp.h"

void cleanup_online_lobby_scene(void) {
    s32 i;
    if (is_split_screen()) {
        TCameraCtrl::set_fullscreen_viewport();
    }
    stop_audio_streams();
    update_lobby_subsystems();
    TLobby::send_logout();
    online_split_on_lobby_shutdown();
    TLobby::free_objects();
    main_task.delete_layer_children();
    main_task.resume_layers();
    (tl_su)->delete_children();
    PPCSync();
    i = 0;
    do {
        render_tick();
        i += 1;
    } while (i < 30);
    cleanup();
    if (online_connect_result == CONNECT_RESULT_OK) {
        run_area_scene_cleanup(&floor_transition_state);
    }
    free_single_player_chr_select();
    release_lobby_player_actions();
    release_bg_multi_textures();
    call_funcs_reverse(lobby_area_reload_callbacks, sizeof(lobby_area_reload_callbacks));
    call_funcs_reverse(online_lobby_scene_callback_table, sizeof(online_lobby_scene_callback_table));
    local_client_id = 0;
    lobby_state_flags = 0;
    clear_resource_load_tasks();
    TKeyBoardControl::update();
    render_tick();
}
