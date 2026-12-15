// sonar-override: psov3 .text:0x801395D8 change
// Online split-screen: mirror P1's initial Ship/Block menu selection onto companion seats.
#include "online_split.h"

void TLobby::handle_team_select() {
    s32 idx;
    if (list_window != NULL) {
        if (list_window->is_decided()) {
            idx = list_window->get_cursor_value();
            list_window->close();
            list_window = NULL;
            online_split_record_dir_action(&protocol_instance->m_game_entries[idx], idx, lobby_window_title_taisen_team,
                                           0);
            protocol_instance->send_action(protocol_instance->m_game_entries[idx], lobby_window_title_taisen_team, "");
            enter_action_sent();
            return;
        }
        if (controller_input_state.sources[0]->pressed & BUTTON_X) {
            idx = list_window->get_cursor_value();
            protocol_instance->send_info(protocol_instance->m_game_entries[idx].tag);
        }
    }
}
