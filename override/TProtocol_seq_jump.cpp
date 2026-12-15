// sonar-override: psov3 .text:0x801DD430 change
// Online split-screen: isolate per-TProtocol* redirect IP/port and meet_user_settings.
#include "online_split.h"

void TProtocol::seq_jump(TRecvPort &port_info, TPlyMeetUserExtension &extension) {
    online_split_proto_set_redirect(this, port_info.ip_addr, port_info.port);
    online_split_proto_set_meet_user(this, &extension);
    if (!online_split_is_companion_protocol(this)) {
        new_ip_addr = port_info.ip_addr;
        new_port = port_info.port;
        meet_user_settings = extension;
        online_split_on_p1_seq_jump(&port_info, &extension);
    }

    close();
    m_is_encrypted = false;
    m_connected = false;
    m_has_meet_user_settings = true;
    m_packet_offset = 0;
    m_packet_size = 0;

    if (send_login3()) {
        m_is_invalid_packet = true;
    } else {
        recv();
    }
}
