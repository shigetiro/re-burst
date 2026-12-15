// sonar-override: psov3 .text:0x801E44D8 change
// Online split-screen: route targeted 0x62 subcommands through the owning seat's TProtocol; route local-to-sibling
// targeted packets through the server (dispatched on receipt without double-applying).
#include "online_split.h"

void game_subcommand::send_to_client(u32 client_id) {
    s32 size = static_cast<game_command_header *>(this)->size * 4;
    int sender_seat = 0;
    TProtocol *proto = online_split_resolve_outbound_protocol(this, size, &sender_seat);
    const u32 sender_cid = online_split_is_in_game() ? (u32)online_split_seat_to_client(sender_seat)
                                                     : (u32)local_client_id;
    if (sender_cid == client_id) {
        dispatching_own_subcommand = 1;
        dispatch_6x_subcommand(this);
        dispatching_own_subcommand = 0;
        return;
    }
    if (proto != NULL) {
        proto->send_pso_data2(client_id, *static_cast<game_command_header *>(this), size);
    }
}
