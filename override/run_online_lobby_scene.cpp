// sonar-override: psov3 .text:0x801A49B0 change
// Online split-screen: initialize split-screen background texture hook (load_bg_multi_textures) alongside the online
// lobby scene callbacks and reset the online split party if dialing/network connect fails.
#include "online_split.h"
#include "pso/ui/window/TWindowSubStatusDisp.h"

void run_online_lobby_scene(void) {
    TLobby *lobby;
    new_game_setup_flags = 0;
    lobby_state_flags = 0;
    set_copy_clear_color_argb(0, 0, 0);
    TKeyBoardControl::update();
    quest_flag_sync_stub();
    reset_controller_input_state();
    clear_area_change_pending();
    set_fallback_main_phase(MAIN_PHASE_TITLE);
    set_queued_main_phase(MAIN_PHASE_ONLINE);
    clear_resource_load_tasks();
    create_map_csn_ctrl();
    create_quad_sprites();
    TLoadCtrl::poll_default();
    clear_load_reset_request();
    install_phase_reset_callback();
    run_load_callback_table(online_lobby_scene_callback_table, sizeof(online_lobby_scene_callback_table));
    load_bg_multi_textures();
    if (is_load_reset_pending()) {
        clear_load_reset_request();
        run_reset_callback();
        TLobby::clear_reset_callback();
        TLoadCtrl::cleanup_scene();
        return;
    }
    TLobby::clear_reset_callback();
    reset_online_story_select();
    load_floor_object_set(15);
    TAdDialingGC::open();
    ((TAdDialingGC *)tl_window)->create();
    online_connect_result = init_network_and_connect();
    TAdDialingGC::set_dial_result(online_connect_result);
    TLoadCtrl::set_poll_input(0);
    while (TAdDialingGC::get_instance() != 0) {
        begin_gx_frame();
        update_controller_input();
        update_keyboard_input_frame();
        main_task.begin_frame();
        main_task.run_task();
        main_task.render();
        main_task.render_screen_overlay();
        process_async_file_reads();
        update_sound_request_slots();
        TAdSinglePlyChrSelectGC::run_save_load_sequence();
        if (static_cast<s8>(poll_reset_request()) != 0) {
            break;
        }
        render_tick();
    }
    TLoadCtrl::set_poll_input(1);
    TAdDialingGC::close();
    if (online_connect_result != CONNECT_RESULT_OK) {
        if (online_split_is_active()) {
            online_split_set_requested(0);
        }
        TAdSinglePlyChrSelectGC::init();
        set_queued_main_phase(MAIN_PHASE_TITLE);
        request_main_phase(MAIN_PHASE_CHAR_SELECT);
        TLoadCtrl::cleanup_scene();
    } else {
        lobby = new TLobby(tl_su);
        new TGameProtocol(tl_su);
        online_lobby_frame_stub();
        TLobby::reset_state_flags();
        if (online_lobby_check_stub() != 0) {
            load_set_gsl_files();
            floor_transition_state.init_range(0);
        } else {
            floor_transition_state.init_range(15);
            floor_transition_state.set_next_floor_index(0);
            set_current_floor_area(15);
            TScene::set_scene(0);
        }
        load_area_scene_and_init(&floor_transition_state);
        TLoadCtrl::cleanup_scene();
        TLobby::process_deferred_player_setup();
        main_task.begin_frame();
        main_task.run_task();
        main_task.render_screen_overlay();
        if (online_lobby_check_stub() != 0) {
            start_udp_test_game();
        } else {
            TLobby::run_join_lobby_connect(lobby);
        }
    }
    actor_frame_tick = 0;
    lobby_floor_reload_pending = 0;
    online_lobby_frame_counter = 0;
    render_tick();
}
