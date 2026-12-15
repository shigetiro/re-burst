// sonar-override: psov3 .text:0x801DD9E0 change
// Online split-screen: isolate meet_user_settings per TProtocol* instance on 0x0E start game.
#include "online_split.h"

void TProtocol::recv_start_game(packet &pkt) {
    int lobby_entry_idx;
    TPlyStartGame tmp = as(TPlyStartGame &, pkt);
    tmp.bswap();

    online_split_proto_set_meet_user(this, &tmp.extension);
    if (!online_split_is_companion_protocol(this)) {
        meet_user_settings = tmp.extension;
    }

    lobby_entry_idx = -1;
    for (int i = 0; i < tmp.header.flags && i < 4; ++i) {
        if ((tmp.lobby_data[i].tag == m_guildcard_tag) == 1) {
            lobby_entry_idx = i;
        }
    }

    if (lobby_entry_idx == -1) {
        for (;;) {
        }
    } else {
        m_joined_game = true;
        if (m_recv_handlers.handle_0E_recv_start_game != nullptr) {
            m_recv_handlers.handle_0E_recv_start_game(tmp.lobby_data, tmp.header.flags, lobby_entry_idx);
        }
    }
}
