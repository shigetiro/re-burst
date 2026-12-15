// sonar-override: psov3 .text:0x801DD4D8 change
// Online split-screen: isolate per-TProtocol* redirect IP/port so concurrent Ship/Block redirects never race.
#include "online_split.h"

void TProtocol::recv_port(packet &pkt) {
    TRecvPort tmp = as(TRecvPort &, pkt);
    tmp.bswap();

    online_split_proto_set_redirect(this, tmp.ip_addr, tmp.port);
    if (!online_split_is_companion_protocol(this)) {
        new_ip_addr = tmp.ip_addr;
        new_port = tmp.port;
    }

    close();
    m_is_encrypted = false;
    m_connected = false;
    m_packet_offset = 0;
    m_packet_size = 0;

    if (send_login3()) {
        m_is_invalid_packet = true;
    }
}
