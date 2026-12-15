// sonar-override: psov3 .text:0x801368B0 change
// Online split-screen: keep Lobby full-screen (split_screen_view_count = 1) whenever entering a Lobby.
#include "online_split.h"
#include "pso/system/scene/OfflineGameScene.h"

void TLobby::handle_lobby_enter(TPlyJoinLobbyEntry *ents, int n, int client_id, int leader, int lobby, int block,
                                int block_high, int event_theme) {
    s32 v4;
    TObjPlayer *p;
    s32 i;
    s32 j;
    TPacket *node;
    if (online_split_is_active() && is_split_screen()) {
        set_split_screen_views(1);
    }
    destroy_all_objects();
    lobby_debug_printf_stub(lobby_debug_lobby_start_format, client_id);
    local_client_id = client_id;
    v4 = lobby;
    lobby_entered_flag = 1;
    join_state_flag = 1;
    lobby_number = lobby;
    block_number = block;
    lobby_block_high = block_high;
    set_player_count(0);
    room_change_pending = 0;
    designated_client_id = leader;
    for (node = (TPacket *)game_protocol_instance->m_down; node != NULL; node = (TPacket *)node->m_next) {
        lobby_debug_printf_stub(lobby_debug_udp_close_ip_format, node->m_dst_addr.addr_bytes[0],
                                node->m_dst_addr.addr_bytes[1], node->m_dst_addr.addr_bytes[2],
                                node->m_dst_addr.addr_bytes[3]);
        delete node;
    }
    for (j = 0; j < CLIENT_SLOT_COUNT; j++) {
        lobby_player_names[j][0] = 0;
    }
    for (i = 0; i < n; i++) {
        strncpy(lobby_player_names[ents[i].client_id], ents[i].name, sizeof(lobby_player_names[0]));
    }
    for (i = 0; i < CLIENT_SLOT_COUNT; i++) {
        p = get_player_by_client_id(i);
        if (p != NULL) {
            delete p;
            lobby_debug_printf_stub(lobby_debug_delete_player_format, i);
        }
    }
    add_lobby_members(ents, n, client_id, leader);
    set_floor_map_variant(get_current_floor(), v4);
    event_theme_id = event_theme;
    request_floor_reload();
    protocol_instance->m_recv_handlers.handle_1A_D5_recv_text = handle_lobby_text;
    online_split_on_p1_lobby_enter(ents, n, lobby, block);
}
