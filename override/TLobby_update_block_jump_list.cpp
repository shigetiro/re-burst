// sonar-override: psov3 .text:0x80139104 change
// Online split-screen: mirror P1's in-lobby Block transfer onto companion seats.
#include "online_split.h"

void TLobby::update_block_jump_list() {
    s32 idx;
    if (list_window != NULL) {
        if (list_window->is_decided()) {
            idx = list_window->get_cursor_value();
            list_window->close();
            list_window = NULL;
            online_split_record_dir_action(&protocol_instance->m_game_entries[idx], idx, lobby_window_title_block_jump,
                                           CMD_A1_BLOCK_LIST);
            protocol_instance->send_action(protocol_instance->m_game_entries[idx], lobby_window_title_block_jump, "");
            enter_action_sent();
            return;
        }
        if (controller_input_state.sources[0]->pressed & BUTTON_X) {
            idx = list_window->get_cursor_value();
            protocol_instance->send_info(protocol_instance->m_game_entries[idx].tag);
        }
    }
}
