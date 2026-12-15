// sonar-override: psov3 .text:0x801352C0 change
// Online split-screen: spawn Seat 0 with PLAYER_CONTROL_ROLE_LOCAL + seat_to_pad(0), skip UDP open, skip local
// siblings in pending remote list, and trigger companion room joins after Seat 0 sends 0x6F burst done.
#include "online_split.h"

void handle_6x71_unblock_game_join(game_subcommand *) {
    TPlyJoinLobbyEntry *e;
    s32 *pend;
    TObjPlayer *p;
    s32 i;

    if (lobby_floor_reload_pending == 0) {
        const s32 p0_role = PLAYER_CONTROL_ROLE_LOCAL + (online_split_is_active() ? online_split_seat_to_pad(0) : 0);
        p = create_player_object(local_client_id, p0_role, TAdSinglePlyChrSelectGC::get_char_index(0xFFFF));
        p->guild_card_tag.copy_from((PlayerGuildCardTag *)&TLobby::protocol_instance->m_guildcard_tag);
        p->reset_motion_fields();
        strncpy(lobby_player_names[local_client_id], p->get_name(), sizeof(lobby_player_names[0]));
        lobby_debug_printf_stub(lobby_debug_make_player_format, local_client_id);
        pend = game_join_pending_clients;
        for (i = 0; i < ARRAY_COUNT(game_join_pending_clients); i++) {
            if (pend[i] != 0) {
                TLobby::send_6x70_player_data(i);
                if (!online_split_is_local_client(i) && get_player_by_client_id(i) == NULL) {
                    e = &lobby_join_entries[i];
                    p = create_player_object(i, PLAYER_CONTROL_ROLE_REMOTE, &e->char_data);
                    p->guild_card_tag.copy_from((PlayerGuildCardTag *)&e->tag);
                    p->reset_motion_fields();
                    if (!online_split_is_active()) {
                        TLobby::open_udp_socket_for_player(i);
                    }
                    lobby_debug_printf_stub(lobby_debug_burst_player_format, i);
                } else {
                    lobby_debug_printf_stub(lobby_debug_duplicate_player_format, i);
                }
            }
            pend[i] = 0;
        }
        TLobby::protocol_instance->send_6F_burst_done();
        TAdSinglePlyChrSelectGC::load_character_from_card(0);
        TLobby::lobby_state = LOBBY_STATE_BURST_DONE;
        online_split_on_p1_burst_done();
    }
}
