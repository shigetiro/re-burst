// sonar-override: psov3 .text:0x8026BCC0 enhancement
// Handles states 28 ("Online & License") and 29 ("System Settings") on the Title Options menu by opening sonarlib's
// overlay and waiting cleanly in state 30 until closed.
#include "preburst_seam.h"

void TWindowOptionCtrl::run_task() {
    switch (state) {
    case 0:
    case 1:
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
        state = 2;
    case 2:
        if (main_menu->is_cancelled()) {
            state = 27;
        } else if (main_menu->is_decided()) {
            state = main_menu->get_selected_value();
        }
        break;
    case 3:
        main_menu->open();
        if (option_menu == NULL) {
            option_menu = create_select_menu_window();
        }
        state = 4;
    case 4:
        if (option_menu->is_cancelled()) {
            state = 1;
        }
        if (handle_input(option_menu->update_selected_item()) != 0) {
            state = 1;
        }
        break;
    case 5:
        start_music_crossfade(30);
        main_menu->open();
        if (sub_menu == NULL) {
            sub_menu = create_list_window();
        }
        state = 6;
    case 6:
        if (sub_menu->is_cancelled()) {
            if (flags & 2) {
                start_music_crossfade(30);
                flags &= ~2;
                sub_menu->clear_cancelled();
            } else {
                stop_audio_streams();
                close_option_window();
                play_area_music("advr.adx");
                state = 1;
                break;
            }
        }
        if (sub_menu->is_decided()) {
            apply_and_close(sub_menu->get_selected_value());
            sub_menu->clear_flag_and_release();
        }
        break;
    case 7:
        main_menu->open();
        if (option_menu == NULL) {
            option_menu = create_sound_mode_menu();
        }
        state = 8;
    case 8:
        sound_mode = option_menu->update_selected_item();
        if (option_menu->is_cancelled()) {
            state = 1;
        }
        break;
    case 9:
        main_menu->open();
        if (sound_balance_window == NULL) {
            sound_balance_window = create_sound_balance_window();
        }
        state = 10;
    case 10:
        if (sound_balance_window->is_cancelled()) {
            s16 b = sound_balance_window->get_sound_effect_gain();
            set_sound_balance(sound_balance_window->get_music_gain(), b);
            state = 1;
        } else if (sound_balance_window->is_active()) {
            s16 b = sound_balance_window->get_sound_effect_gain();
            set_sound_balance(sound_balance_window->get_music_gain(), b);
            state = 1;
        }
        break;
    case 11:
        if (TObjBoss2Tunnel::save_snapshot() != 1) {
            state = 14;
        } else {
            save_screen_snapshot();
            state = 12;
        }
        break;
    case 12:
        if (TObjBoss2Tunnel::load_snapshot() != 0) {
            main_menu->open();
            if (snap_shot_window == NULL) {
                snap_shot_window = create_snap_shot_window();
            }
            state = 13;
        }
        break;
    case 13:
        if (snap_shot_window->is_done()) {
            state = 1;
        }
        break;
    case 14:
        if (card_format_dialog == NULL) {
            card_format_dialog = new TSnapshotFileSetup(this);
        }
        main_menu->open();
        state = 15;
    case 15: {
        s32 r = card_format_dialog->get_result();
        if (r == 1 || r == 2) {
            card_format_dialog->queue_destruction();
            card_format_dialog = NULL;
            if (r == 1) {
                state = 11;
            } else {
                state = 1;
            }
        } else if (r == 3) {
            request_main_phase(MAIN_PHASE_RESET);
        }
        break;
    }
    case 16:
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
        state = 17;
    case 17:
        if (sub_menu->is_cancelled()) {
            state = 1;
        } else if (sub_menu->is_decided()) {
            state = sub_menu->get_selected_value();
        }
        break;
    case 18:
        sub_menu->open();
        if (option_menu == NULL) {
            option_menu = create_udp_option_menu();
        }
        state = 19;
    case 19:
        set_udp_option(option_menu->update_selected_item());
        if (option_menu->is_cancelled()) {
            state = 16;
        }
        break;
    case 20:
    case 21:
        state = 23;
        break;
    case 22:
        if (confirm_menu->is_cancelled()) {
            state = 16;
        }
        if (confirm_menu->is_decided()) {
            state = 23;
        }
        break;
    case 23:
        if (yes_no_window == NULL) {
            switch (sub_menu->get_selected_value()) {
            case 20:
                yes_no_window = open_yes_no_window(34, 208);
                break;
            case 21:
                yes_no_window = open_yes_no_window(36, 208);
                break;
            }
        }
        sub_menu->open();
        state = 24;
    case 24:
        if (yes_no_window->is_cancelled()) {
            state = 16;
        } else if (yes_no_window->is_child_visible()) {
            if (yes_no_window->get_selected_value() == 0) {
                if (sub_menu->get_selected_value() == 20) {
                    dial_selection = 1;
                } else {
                    dial_selection = 3;
                }
                state = 27;
            } else {
                state = 16;
            }
        }
        break;
    case 25:
        if (serial_info_window == NULL) {
            serial_info_window = TWindowOptionCtrl::create_serial_info_window(TWindowOptionCtrl::get_option_entry(207), 1);
        }
        main_menu->open();
        state = 26;
    case 26:
        if (test_pressed_buttons_packed(&controller_input_state.controllers[0], 6) ||
            test_controller_flag_4c_color(&controller_input_state.keyboard, 6)) {
            play_sound_effect(0x52F16, 0, 0, 0);
            state = 1;
        }
        break;
    case 27:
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
    case 30:
        if (preburst_ui_is_open() == 0) {
            state = 1;
        }
        break;
    }
}
