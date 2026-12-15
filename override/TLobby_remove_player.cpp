// sonar-override: psov3 .text:0x801361E8 change
// Online split-screen: notify OnlineSplitCoordinator if a local companion seat is removed from the game room.
#include "online_split.h"

void TLobby::remove_player(unsigned int client, int new_leader_id, int join_state) {
    TObjPlayer *p;
    TPacket *n;
    designated_client_id = new_leader_id;
    join_state_flag = join_state;
    online_split_on_player_remove(client);
    p = get_player_by_client_id(client);
    if (p != NULL) {
        for (n = (TPacket *)game_protocol_instance->m_down; n != NULL; n = (TPacket *)n->m_next) {
            if (n->m_id == client) {
                lobby_debug_printf_stub(lobby_debug_udp_close_ip_format, n->m_dst_addr.addr_bytes[0],
                                        n->m_dst_addr.addr_bytes[1], n->m_dst_addr.addr_bytes[2],
                                        n->m_dst_addr.addr_bytes[3]);
                delete n;
                break;
            }
        }
        delete p;
    }
    strncpy(lobby_player_names[client], "", sizeof(lobby_player_names[0]));
    if (lobby_state == LOBBY_STATE_UI_DESTROYED) {
        lobby_floor_reload_pending = 1;
    }
    if (current_dialog_window != 0) {
        current_dialog_window->close();
        current_dialog_window = 0;
    }
    if (quest_download_active == 0) {
        main_task.resume_layers();
    }
}
