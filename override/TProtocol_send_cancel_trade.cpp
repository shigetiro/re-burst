// sonar-override: psov3 .text:0x801DA2A4 change
// Online split-screen: route outbound 0xD4 cancel trade through the owning seat's TProtocol.
#include "online_split.h"

void TProtocol::send_cancel_trade() {
    if (this == TLobby::protocol_instance) {
        TProtocol *target = online_split_resolve_social_protocol();
        if (target != nullptr && target != this) {
            target->send_cancel_trade();
            return;
        }
    }
    packet_header header;
    header.command = CMD_D4_TRADE_RESULT;
    header.flags = 0;
    header.size = sizeof(header);
    header.bswap();
    send(&header, sizeof(header));
}
