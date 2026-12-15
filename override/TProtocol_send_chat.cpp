// sonar-override: psov3 .text:0x801DCA14 change
// Online split-screen: route outbound 0x06 chat through the owning seat's TProtocol (keyboard chat bar remains Seat 0).
#include "online_split.h"

void TProtocol::send_chat(TPlyGuildCardTag &tag, char *mesg) {
    if (this == TLobby::protocol_instance) {
        TProtocol *target = online_split_resolve_social_protocol();
        if (target != nullptr && target != this) {
            TPlyGuildCardTag seat_tag = target->m_guildcard_tag;
            target->send_chat(seat_tag, mesg);
            return;
        }
    }
    if (m_connected) {
        TMessageBox tmp;

        memset(&tmp, 0, sizeof(tmp));
        tmp.header.command = CMD_06_CHAT;
        tmp.header.flags = 0;
        tmp.tag = tag;
        strncpy(tmp.mesg, mesg, sizeof(tmp.mesg) - 1);
        tmp.header.size = (strlen(tmp.mesg) + 16) & ~3;
        const u16 size = tmp.header.size;

        tmp.bswap();

        send(&tmp, size);
    }
}
