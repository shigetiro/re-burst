// sonar-override: psov3 .text:0x801DA3E8 change
// Online split-screen: route outbound 0xD2 trade ready through the owning seat's TProtocol.
#include "online_split.h"

void TProtocol::send_trade_ready() {
    if (this == TLobby::protocol_instance) {
        TProtocol *target = online_split_resolve_social_protocol();
        if (target != nullptr && target != this) {
            target->send_trade_ready();
            return;
        }
    }
    packet_header header;
    header.command = CMD_D2_TRADE_READY;
    header.flags = 0;
    header.size = sizeof(header);
    header.bswap();
    send(&header, sizeof(header));
}
