// sonar-override: psov3 .text:0x801392F8 change
// Online split-screen: enforce the room-capacity guard ((4 - entry.num_players) >= local_seat_count) before joining an
// existing room, showing a clear message without splitting the party when open slots are insufficient.
#include "online_split.h"

void TLobby::update_game_list_menu() {
    if (list_window != NULL) {
        if (list_window->is_decided()) {
            char cap_err[192];
            lobby_selected_game_list_index = list_window->get_cursor_value();
            list_window->close();
            list_window = NULL;
            cap_err[0] = '\0';
            if (!online_split_check_room_capacity(&protocol_instance->m_game_entries[lobby_selected_game_list_index],
                                                  cap_err, sizeof(cap_err))) {
                handle_error(cap_err);
                return;
            }
            if (protocol_instance->m_game_entries[lobby_selected_game_list_index].flags & 2) {
                open_keyboard_window();
                return;
            }
            online_split_on_p1_join_room(&protocol_instance->m_game_entries[lobby_selected_game_list_index], "");
            protocol_instance->send_action(protocol_instance->m_game_entries[lobby_selected_game_list_index], "", "");
            destroy_lobby_ui();
            return;
        }
        if (list_window->is_cancelled()) {
            list_window->close();
            list_window = NULL;
            close_all_windows();
            return;
        }
        if (controller_input_state.sources[0]->pressed & BUTTON_X) {
            lobby_selected_game_list_index = list_window->get_cursor_value();
            if (lobby_selected_game_list_index < protocol_instance->m_entry_count) {
                protocol_instance->send_info(protocol_instance->m_game_entries[lobby_selected_game_list_index].tag);
            }
        }
    }
}
