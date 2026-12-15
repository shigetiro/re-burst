// sonar-override: psov3 .text:0x801A3E98 change
// Online split-screen: when returning from a game room to the Lobby, upload & save all N characters (0x98 via
// TLobby::send_game_character), restore full-screen views (set_split_screen_views(1)), and send all N seats back
// into the target lobby (0x84 via TLobby::send_room_change).
#include "online_split.h"

void reload_lobby_floor_scene(void) {
    TObject holder(NULL);
    TLobby::clear_game_join_handlers();
    TLobby::reset_state_flags();
    TObjPlayer::send_local_player_invisible();
    stop_audio_streams();
    process_pending_resources();
    reset_controller_input_state();
    TLobby::send_game_character();
    online_split_on_return_to_lobby_begin();
    render_tick();
    render_tick();
    leader_selection.find_leader_section_id(designated_client_id);
    TLobby::free_objects();
    main_task.delete_layer_children();
    main_task.resume_layers();
    promote_area_floor(&floor_transition_state);
    TLobby::reset_counter();
    reset_reload_story_select();
    free_area_event_sets();
    clear_floor_population();
    TKeyBoardControl::update();
    create_map_csn_ctrl();
    create_quad_sprites();
    TLoadCtrl::start_loading(TLoadCtrl::LOADING_MODE_FLOOR);
    load_floor_object_set(15);
    initialize_floor_transition(&floor_transition_state, 15, TLobby::lobby_number);
    floor_transition_state.set_next_floor_index(0);
    set_current_floor_area(15);
    TScene::set_scene(TLobby::lobby_number);
    load_area_scene_and_init(&floor_transition_state);
    load_battle_param_entry();
    TLoadCtrl::cleanup_scene();
    main_task.begin_frame();
    main_task.run_task();
    main_task.render_screen_overlay();
    load_quest_story_flags(0);
    reload_lobby_floor_stub();
    TLobby::process_deferred_player_setup();
    TLobby::install_game_join_handlers();
    TObjPlayer::send_local_player_visible();
    TLobby::send_room_change(TLobby::lobby_number);
    init_jungle_key_slots();
    lobby_floor_reload_pending = 0;
}
