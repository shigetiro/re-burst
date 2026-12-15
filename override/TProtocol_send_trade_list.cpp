// sonar-override: psov3 .text:0x801DA4A0 change
// Online split-screen: route outbound 0xD0 trade list through the owning seat's TProtocol.
#include "online_split.h"

void TProtocol::send_trade_list(TTradeList *list) {
    if (this == TLobby::protocol_instance) {
        TProtocol *target = online_split_resolve_social_protocol();
        if (target != nullptr && target != this) {
            target->send_trade_list(list);
            return;
        }
    }
    char message[128];
    sprintf(message, "SndTradeList %d %d", list->item_count, list->target_client_id);
    TTradeList pkt = *list;
    pkt.header.command = CMD_D0_TRADE_LIST;
    pkt.header.flags = 0;
    pkt.header.size = sizeof(pkt);
    pkt.bswap();
    send(&pkt, sizeof(pkt));
}
