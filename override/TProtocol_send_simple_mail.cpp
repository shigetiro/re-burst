// sonar-override: psov3 .text:0x801DB878 change
// Online split-screen: route outbound 0x81 simple mail through the owning seat's TProtocol.
#include "online_split.h"

void TProtocol::send_simple_mail(TChatMessage &message) {
    if (this == TLobby::protocol_instance) {
        TProtocol *target = online_split_resolve_social_protocol();
        if (target != nullptr && target != this) {
            target->send_simple_mail(message);
            return;
        }
    }
    if (m_connected != 0) {
        message.header.command = CMD_81_SIMPLE_MAIL;
        message.header.flags = 0;
        message.header.size = 544;
        message.bswap();
        send(&message, 544);
    }
}
