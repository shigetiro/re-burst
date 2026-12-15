// sonar-override: psov3 .text:0x801E4534 change
// Online split-screen: route game_subcommand::send() to the owning seat's TProtocol and record companion broadcasts
// so Seat 0's World Sink drops their server-relayed echoes without double-applying.
#include "online_split.h"

void game_subcommand::send() {
    game_command_header *packet = static_cast<game_command_header *>(this);
    int size = packet->size * 4;
    int sender_seat = 0;
    TProtocol *proto = online_split_resolve_outbound_protocol(packet, size, &sender_seat);
    if (proto != NULL) {
        online_split_note_local_broadcast(sender_seat, packet, size);
        proto->send_pso_data(*packet, size);
    }
}
