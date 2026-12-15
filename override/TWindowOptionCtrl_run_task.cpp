// sonar-override: psov3 .text:0x8026BCC0 enhancement
// Handles states 31 ("Players & Controllers"), 28 ("Online & License"), and 29 ("System Settings") on the Title
// Options menu by opening sonarlib's overlay and waiting cleanly in state 30 until closed.
#include "preburst_seam.h"

void TWindowOptionCtrl::run_task() {
    switch (state) {
    case STATE_INIT:
    case STATE_OPEN_MAIN_MENU:
        if (serial_info_window != NULL) {
            serial_info_window->close();
            serial_info_window = NULL;
        }
        if (yes_no_window != NULL) {
            yes_no_window->close();
            yes_no_window = NULL;
        }
        if (snap_shot_window != NULL) {
            snap_shot_window->close();
            snap_shot_window = NULL;
        }
        if (sound_balance_window != NULL) {
            sound_balance_window->close();
            sound_balance_window = NULL;
        }
        if (option_menu != NULL) {
            option_menu->close();
            option_menu = NULL;
        }
        if (sub_menu != NULL) {
            sub_menu->close();
            sub_menu = NULL;
        }
        if (main_menu == NULL) {
            main_menu = create_menu();
        }
        main_menu->clear_transition_flag();
        main_menu->clear_flag_and_release();
        state = STATE_MAIN_MENU;
    case STATE_MAIN_MENU:
        if (main_menu->is_cancelled()) {
            state = STATE_END;
        } else if (main_menu->is_decided()) {
            state = main_menu->get_selected_value();
        }
        break;
    case STATE_OPEN_LANGUAGE:
        main_menu->open();
        if (option_menu == NULL) {
            option_menu = create_select_menu_window();
        }
        state = STATE_LANGUAGE;
    case STATE_LANGUAGE:
        if (option_menu->is_cancelled()) {
            state = STATE_OPEN_MAIN_MENU;
        }
        if (handle_input(option_menu->update_selected_item()) != 0) {
            state = STATE_OPEN_MAIN_MENU;
        }
        break;
    case STATE_OPEN_BGM_TEST:
        start_music_crossfade(30);
        main_menu->open();
        if (sub_menu == NULL) {
            sub_menu = create_list_window();
        }
        state = STATE_BGM_TEST;
    case STATE_BGM_TEST:
        if (sub_menu->is_cancelled()) {
            if (flags & 2) {
                start_music_crossfade(30);
                flags &= ~2;
                sub_menu->clear_cancelled();
            } else {
                stop_audio_streams();
                close_option_window();
                play_area_music("advr.adx");
                state = STATE_OPEN_MAIN_MENU;
                break;
            }
        }
        if (sub_menu->is_decided()) {
            apply_and_close(sub_menu->get_selected_value());
            sub_menu->clear_flag_and_release();
        }
        break;
    case STATE_OPEN_SOUND:
        main_menu->open();
        if (option_menu == NULL) {
            option_menu = create_sound_mode_menu();
        }
        state = STATE_SOUND;
    case STATE_SOUND:
        sound_mode = option_menu->update_selected_item();
        if (option_menu->is_cancelled()) {
            state = STATE_OPEN_MAIN_MENU;
        }
        break;
    case STATE_OPEN_SOUND_BALANCE:
        main_menu->open();
        if (sound_balance_window == NULL) {
            sound_balance_window = create_sound_balance_window();
        }
        state = STATE_SOUND_BALANCE;
    case STATE_SOUND_BALANCE:
        if (sound_balance_window->is_cancelled()) {
            s16 b = sound_balance_window->get_sound_effect_gain();
            set_sound_balance(sound_balance_window->get_music_gain(), b);
            state = STATE_OPEN_MAIN_MENU;
        } else if (sound_balance_window->is_active()) {
            s16 b = sound_balance_window->get_sound_effect_gain();
            set_sound_balance(sound_balance_window->get_music_gain(), b);
            state = STATE_OPEN_MAIN_MENU;
        }
        break;
    case STATE_CHECK_SNAPSHOT_FILE:
        if (TObjBoss2Tunnel::check_snapshot_file() != SNAPSHOT_FILE_CHECK_FOUND) {
            state = STATE_OPEN_CARD_SETUP;
        } else {
            start_snapshot_read();
            state = STATE_READ_SNAPSHOT;
        }
        break;
    case STATE_READ_SNAPSHOT:
        if (TObjBoss2Tunnel::poll_snapshot_card_access() != 0) {
            main_menu->open();
            if (snap_shot_window == NULL) {
                snap_shot_window = create_snap_shot_window();
            }
            state = STATE_SNAPSHOT_WINDOW;
        }
        break;
    case STATE_SNAPSHOT_WINDOW:
        if (snap_shot_window->is_done()) {
            state = STATE_OPEN_MAIN_MENU;
        }
        break;
    case STATE_OPEN_CARD_SETUP:
        if (card_format_dialog == NULL) {
            card_format_dialog = new TSnapshotFileSetup(this);
        }
        main_menu->open();
        state = STATE_CARD_SETUP;
    case STATE_CARD_SETUP: {
        TSnapshotFileSetup::result_id r = card_format_dialog->get_result();
        if (r == TSnapshotFileSetup::RESULT_FILE_READY || r == TSnapshotFileSetup::RESULT_CANCELLED) {
            card_format_dialog->queue_destruction();
            card_format_dialog = NULL;
            if (r == TSnapshotFileSetup::RESULT_FILE_READY) {
                state = STATE_CHECK_SNAPSHOT_FILE;
            } else {
                state = STATE_OPEN_MAIN_MENU;
            }
        } else if (r == TSnapshotFileSetup::RESULT_MANAGE_MEMORY_CARD) {
            request_main_phase(MAIN_PHASE_RESET);
        }
        break;
    }
    case STATE_OPEN_NETWORK_OPTION:
        if (yes_no_window != NULL) {
            yes_no_window->close();
            yes_no_window = NULL;
        }
        if (option_menu != NULL) {
            option_menu->close();
            option_menu = NULL;
        }
        if (confirm_menu != NULL) {
            confirm_menu->close();
            confirm_menu = NULL;
        }
        if (sub_menu == NULL) {
            sub_menu = create_sub_menu_window();
        }
        main_menu->open();
        sub_menu->clear_transition_flag();
        sub_menu->clear_flag_and_release();
        state = STATE_NETWORK_OPTION;
    case STATE_NETWORK_OPTION:
        if (sub_menu->is_cancelled()) {
            state = STATE_OPEN_MAIN_MENU;
        } else if (sub_menu->is_decided()) {
            state = sub_menu->get_selected_value();
        }
        break;
    case STATE_OPEN_UDP_OPTION:
        sub_menu->open();
        if (option_menu == NULL) {
            option_menu = create_udp_option_menu();
        }
        state = STATE_UDP_OPTION;
    case STATE_UDP_OPTION:
        set_udp_option(option_menu->update_selected_item());
        if (option_menu->is_cancelled()) {
            state = STATE_OPEN_NETWORK_OPTION;
        }
        break;
    case STATE_PROVIDER_OPTION:
    case STATE_BUY_LICENSE:
        state = STATE_OPEN_YES_NO;
        break;
    case STATE_CONFIRM_MENU_UNUSED:
        if (confirm_menu->is_cancelled()) {
            state = STATE_OPEN_NETWORK_OPTION;
        }
        if (confirm_menu->is_decided()) {
            state = STATE_OPEN_YES_NO;
        }
        break;
    case STATE_OPEN_YES_NO:
        if (yes_no_window == NULL) {
            switch (sub_menu->get_selected_value()) {
            case STATE_PROVIDER_OPTION:
                yes_no_window = open_yes_no_window(TEXT_OPTIONS_NETWORK_SETUP_PROMPT, 208);
                break;
            case STATE_BUY_LICENSE:
                yes_no_window = open_yes_no_window(TEXT_OPTIONS_LICENSE_PURCHASE_PROMPT, 208);
                break;
            }
        }
        sub_menu->open();
        state = STATE_YES_NO;
    case STATE_YES_NO:
        if (yes_no_window->is_cancelled()) {
            state = STATE_OPEN_NETWORK_OPTION;
        } else if (yes_no_window->is_child_visible()) {
            if (yes_no_window->get_selected_value() == 0) {
                if (sub_menu->get_selected_value() == STATE_PROVIDER_OPTION) {
                    dial_selection = DIAL_SELECTION_NETWORK_SETUP;
                } else {
                    dial_selection = DIAL_SELECTION_LICENSE_PURCHASE;
                }
                state = STATE_END;
            } else {
                state = STATE_OPEN_NETWORK_OPTION;
            }
        }
        break;
    case STATE_OPEN_SERIAL_INFO:
        if (serial_info_window == NULL) {
            serial_info_window = create_serial_info_window(get_option_entry(207), 1);
        }
        main_menu->open();
        state = STATE_SERIAL_INFO;
    case STATE_SERIAL_INFO:
        if (test_pressed_buttons_packed(&controller_input_state.controllers[0], BUTTON_B | BUTTON_A) ||
            test_controller_flag_4c_color(&controller_input_state.keyboard, BUTTON_B | BUTTON_A)) {
            play_sound_effect(0x52F16, 0, 0, 0);
            state = STATE_OPEN_MAIN_MENU;
        }
        break;
    case STATE_END:
        flags |= 1;
        break;
    case 28:
        main_menu->open();
        preburst_ui_open_online_manage();
        state = 30;
        break;
    case 29:
        main_menu->open();
        preburst_ui_open_settings();
        state = 30;
        break;
    case 31:
        main_menu->open();
        preburst_ui_open_players();
        state = 30;
        break;
    case 30:
        if (preburst_ui_is_open() == 0) {
            state = 1;
        }
        break;
    }
}
