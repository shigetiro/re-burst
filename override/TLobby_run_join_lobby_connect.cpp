// sonar-override: psov3 .text:0x801399B8 change
// Online split-screen: after Seat 0 connects to the chosen server, open companion TProtocol sessions for Seats 1..N-1
// and report any seat-specific license or server connection rejection cleanly.
#include "online_split.h"

void TLobby::run_join_lobby_connect(TObject *parent) {
    DateStamp date;
    TAdDialingMessageWindow *win;
    server_connect_result res;
    char split_err[192];

    if (connection_lost == 0) {
        reset_controller_input_state();
        getDateStamp(&date);
        DateToSeconds(&date, &date_seconds);
        new TDialCut(parent);
        join_state_flag = 1;
        win = create_dialing_message_window(get_connection_message_text(TEXT_CONNECTION_MESSAGES_CONNECTING_TO_DNS), 1);
        switch (lobby_server_choice_stub()) {
        case 0:
        case 1:
            CONNECT_TO_LOBBY_SERVER(res, join_lobby_server_table)
            break;
        case 2:
            CONNECT_TO_LOBBY_SERVER(res, join_lobby_ss702_server_table)
            break;
        case 3:
        default:
            CONNECT_TO_LOBBY_SERVER(res, join_lobby_ddplanet_server_table)
            break;
        }
        if (res == SERVER_CONNECT_OK && online_split_is_active()) {
            split_err[0] = '\0';
            if (!online_split_on_connect_start(split_err, sizeof(split_err))) {
                if (win != NULL) {
                    win->queue_destruction();
                }
                if (protocol_instance != NULL) {
                    protocol_instance->close();
                }
                show_dialog_value_line(split_err[0] != '\0' ? split_err : "Companion player failed to connect.");
                if (current_dialog_window != NULL) {
                    current_dialog_window->reparent_to_main_ctrl();
                }
                init_player_window_effect();
                join_lobby_idle_timer = 0;
                lobby_state = LOBBY_STATE_CONNECTION_LOST;
                connection_lost = 1;
                return;
            }
        }
        if (win != NULL) {
            win->queue_destruction();
        }
        switch (res) {
        case SERVER_CONNECT_OK:
            return;
        case SERVER_CONNECT_OPEN_FAILED:
            disconnect_with_message(TEXT_ONLINE_MESSAGES_SERVER_CONNECT_FAILED);
            break;
        case SERVER_CONNECT_RESOLVE_FAILED:
            disconnect_with_message(TEXT_ONLINE_MESSAGES_CHECK_PROVIDER_SETTINGS);
            break;
        default:
            disconnect_with_message(TEXT_ONLINE_MESSAGES_SERVER_CONNECT_FAILED);
            break;
        }
    }
}
