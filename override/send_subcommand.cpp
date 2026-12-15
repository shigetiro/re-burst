// sonar-override: psov3 .text:0x801E4570 change
// Online split-screen: route outbound 0x60 broadcasts to the owning seat's TProtocol and record companion broadcasts
// so Seat 0's World Sink drops their server-relayed echoes without double-applying.
#include "online_split.h"

void send_subcommand(game_subcommand *cmd) {
    game_command_header *packet = static_cast<game_command_header *>(cmd);
    s32 size = packet->size * 4;
    int sender_seat = 0;
    TProtocol *proto = online_split_resolve_outbound_protocol(packet, size, &sender_seat);
    if (proto != NULL) {
        online_split_note_local_broadcast(sender_seat, packet, size);
        proto->send_pso_data(*packet, size);
    }
    dispatching_own_subcommand = 1;
    dispatch_6x_subcommand(packet);
    dispatching_own_subcommand = 0;
}
