// sonar-override: psov3 .text:0x801D9EEC change
// Online split-screen: fan out 0xAC quest barrier across all companion seats when Seat 0 sends it.
#include "online_split.h"

void TProtocol::send_quest_barrier() {
    packet_header header;
    header.command = CMD_AC_QUEST_BARRIER;
    header.flags = 0;
    header.size = sizeof(header);
    header.bswap();
    send(&header, sizeof(header));
    if (this == TLobby::protocol_instance) {
        online_split_send_quest_barrier_all();
    }
}
