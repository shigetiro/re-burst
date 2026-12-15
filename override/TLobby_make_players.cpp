// sonar-override: psov3 .text:0x80136A8C change
// Online split-screen: spawn Seat 0 with PLAYER_CONTROL_ROLE_LOCAL + seat_to_pad(0) and trigger companion room joins
// once Seat 0 finishes 0x6F burst done.
#include "online_split.h"

void TLobby::make_players() {
    TObjPlayer *p;
    TObjPlayer *q;
    const s32 p0_role = PLAYER_CONTROL_ROLE_LOCAL + (online_split_is_active() ? online_split_seat_to_pad(0) : 0);
    if (online_lobby_check_stub() != 0) {
        p = create_player_object(local_client_id, p0_role, TAdSinglePlyChrSelectGC::get_char_index(0xFFFF));
        p->guild_card_tag.copy_from((PlayerGuildCardTag *)&protocol_instance->m_guildcard_tag);
        p->reset_motion_fields();
        strncpy(lobby_player_names[local_client_id], p->get_name(), sizeof(lobby_player_names[0]));
        lobby_debug_printf_stub(lobby_debug_make_player_format, local_client_id);
        protocol_instance->send_6F_burst_done();
        lobby_state = LOBBY_STATE_BURST_DONE;
        p = create_player_object(1 - local_client_id, PLAYER_CONTROL_ROLE_REMOTE,
                                 TAdSinglePlyChrSelectGC::get_char_index(0));
        if (p != NULL) {
            PlayerSyncRecord record;
            p->fill_player_record(&record);
            bswap_player_data(&record);
            record.area = 0;
            record.floor = 0;
            delete p;
            q = create_remote_player_object(&record);
            if (q != NULL) {
                q->reset_motion_fields();
            }
        }
    } else if (local_client_id == designated_client_id) {
        p = create_player_object(local_client_id, p0_role, TAdSinglePlyChrSelectGC::get_char_index(0xFFFF));
        p->guild_card_tag.copy_from((PlayerGuildCardTag *)&protocol_instance->m_guildcard_tag);
        p->reset_motion_fields();
        strncpy(lobby_player_names[local_client_id], p->get_name(), sizeof(lobby_player_names[0]));
        lobby_debug_printf_stub(lobby_debug_make_player_format, local_client_id);
        protocol_instance->send_6F_burst_done();
        lobby_state = LOBBY_STATE_BURST_DONE;
        online_split_on_p1_burst_done();
    }
}
