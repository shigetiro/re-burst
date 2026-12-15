// sonar-override: psov3 .text:0x801A4820 change
// Online split-screen: render multi-viewport frames via run_split_screen_frame() when split-screen views are active
// inside an online non-quest room.
#include "pso/system/GameModeQueries.h"

void run_online_non_quest_frame() {
    s32 frame_count;
    begin_gx_frame();
    update_controller_input();
    update_keyboard_input_frame();
    if (is_split_screen()) {
        run_split_screen_frame();
    } else {
        main_task.begin_frame();
        main_task.run_task();
        main_task.render_shadows();
        main_task.render();
        main_task.render_screen_overlay();
    }
    process_async_file_reads();
    update_sound_request_slots();
    TAdSinglePlyChrSelectGC::run_save_load_sequence();
    noop();
    take_snapshot();
    run_challenge_frame();
    if ((TLobby::connection_lost == 0) &&
        (poll_memcard_result((int)(s8)TAdSinglePlyChrSelectGC::get_chr_select_state()) != MEMCARD_RESULT_BUSY)) {
        if (TAdPlayerLoadGC::probe_card_slot((s8)TAdSinglePlyChrSelectGC::get_chr_select_state()) != 0) {
            online_lobby_frame_counter = 0;
        } else {
            frame_count = online_lobby_frame_counter + 1;
            online_lobby_frame_counter = frame_count;
            if (frame_count > 12) {
                TLobby::disconnect_protocol();
            }
        }
    }
    update_periodic_tick();
    if (is_area_reload_pending() != 0) {
        start_quest_mission();
        clear_area_reload_pending();
    }
    if (is_area_change_pending() != 0) {
        change_floor_reload_area();
        clear_area_change_pending();
    }
    if (is_floor_reload_pending()) {
        reload_floor_scene();
        clear_floor_reload_pending();
    }
    if (lobby_floor_reload_pending == 1) {
        reload_lobby_floor_scene();
    }
    if ((static_cast<s8>(poll_reset_request()) != 0) || ((s32)TLobby::idle_timeout_active == 1)) {
        init_chr_select();
    }
    if (is_ready() != 0) {
        TLobby::send_logout();
        request_main_phase(MAIN_PHASE_RESET);
    }
    render_tick();
}
