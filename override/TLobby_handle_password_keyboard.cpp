// sonar-override: psov3 .text:0x80138D3C change
// Online split-screen: record room & password when P1 submits a room password so companion seats join with the same
// password.
#include "online_split.h"

void TLobby::handle_password_keyboard() {
    char *text;

    if (lobby_keyboard_controller != NULL) {
        if (lobby_keyboard_controller->is_cancelled()) {
            lobby_keyboard_controller->queue_destruction();
            lobby_keyboard_controller = NULL;
            close_all_windows();
            return;
        }
        if (lobby_keyboard_controller->is_confirmed()) {
            text = lobby_keyboard_controller->realloc_buffer();
            online_split_on_p1_join_room(&protocol_instance->m_game_entries[lobby_selected_game_list_index], text);
            protocol_instance->send_action(protocol_instance->m_game_entries[lobby_selected_game_list_index], "", text);
            delete[] text;
            lobby_keyboard_controller->queue_destruction();
            lobby_keyboard_controller = NULL;
            lobby_keyboard_prompt_window->close();
            lobby_keyboard_prompt_window = NULL;
            destroy_lobby_ui();
        }
    }
}
