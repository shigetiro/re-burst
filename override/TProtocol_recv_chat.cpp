// sonar-override: psov3 .text:0x801DDCC8 change
// Online split-screen: deduplicate inbound 0x06 chat on Seat 0 so chat balloons and log lines never appear N times.
#include "online_split.h"

void TProtocol::recv_chat(packet &pkt) {
    TMessageBox tmp = as(TMessageBox &, pkt);
    tmp.bswap();
    if (!online_split_should_dispatch_inbound_chat_or_msg(this)) {
        return;
    }
    if (m_recv_handlers.handle_06_recv_chat != nullptr) {
        m_recv_handlers.handle_06_recv_chat(tmp.tag, tmp.mesg);
    }
}
