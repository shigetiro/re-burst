// sonar-override: psov3 .text:0x8026D250 change
// Online split-screen: guard individual death return to Pioneer 2 while any local sibling is still alive so one local
// player cannot split floors from siblings; once all local players are defeated, accepting returns all local seats
// to Pioneer 2 together.
#include "online_split.h"

void TWindowReturnCity::run_task() {
    s32 selected_value;
    if (TLobby::connection_lost != 1) {
        switch (state) {
        case STATE_DONE:
            break;
        case STATE_INIT:
            state = STATE_PROMPT;
        case STATE_PROMPT:
            if ((query_battle_state() == 0) || ((s32)client_scan_index != 4)) {
                TWindowCtrl::clear_return_city_open();
                TWindowCtrl::show_client_lock_on_window(client);
                TWindowCtrl::clear_flag_2();
                queue_destruction();
                state = STATE_DONE;
                return;
            }
            if (online_split_is_in_game() && online_split_any_local_player_alive()) {
                TWindowCtrl::clear_return_city_open();
                TWindowCtrl::show_client_lock_on_window(client);
                TWindowCtrl::clear_flag_2();
                queue_destruction();
                state = STATE_DONE;
                return;
            }
            if (yes_no_window->is_cancelled()) {
                TWindowCtrl::clear_return_city_open();
                TWindowCtrl::show_client_lock_on_window(client);
                TWindowCtrl::clear_flag_2();
                queue_destruction();
                state = STATE_DONE;
                return;
            }
            if (yes_no_window->is_child_visible()) {
                selected_value = yes_no_window->get_selected_value();
                if (selected_value == 0) {
                    client_scan_index = client;
                    new TFadeOut(tl_00, return_to_city_after_defeat);
                    state = STATE_DONE;
                }
                if (selected_value == 1) {
                    TWindowCtrl::clear_return_city_open();
                    TWindowCtrl::show_client_lock_on_window(client);
                    TWindowCtrl::clear_flag_2();
                    queue_destruction();
                    state = STATE_DONE;
                }
            }
            break;
        }
    }
}
