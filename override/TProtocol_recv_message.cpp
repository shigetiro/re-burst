// sonar-override: psov3 .text:0x801DD570 change
// Online split-screen: deduplicate inbound 0x11 server messages on Seat 0 (while allowing companion room-join error
// checks).
#include "online_split.h"

void TProtocol::recv_message(packet &pkt) {
    TMessageBox tmp = as(TMessageBox &, pkt);
    tmp.bswap();
    if (!online_split_should_dispatch_inbound_chat_or_msg(this)) {
        return;
    }
    if (m_recv_handlers.handle_11_recv_message != nullptr) {
        m_recv_handlers.handle_11_recv_message(tmp.mesg, tmp.header.flags);
    }
}
