// sonar-override: psov3 .text:0x801DD970 change
// Online split-screen: only Seat 0 writes global game_variations on 0x64 join game; companions preserve Seat 0's copy.
#include "online_split.h"

void TProtocol::recv_start_game3(packet &pkt) {
    TPlyJoinGame tmp = as(TPlyJoinGame &, pkt);
    tmp.bswap();

    if (!online_split_is_companion_protocol(this)) {
        memcpy(game_variations, tmp.variations, sizeof(game_variations));
    }
    m_joined_game = true;

    if (m_recv_handlers.handle_64_recv_start_game3 != nullptr) {
        m_recv_handlers.handle_64_recv_start_game3(tmp);
    }
}
