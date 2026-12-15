// sonar-override: psov3 .text:0x801E43E4 change
// Online split-screen: route targeted long 0x6D subcommands through the owning seat's TProtocol; send local-to-sibling
// targeted packets through the server and dispatch on receipt without double-applying.
#include "online_split.h"

void long_game_command_union::send_to_client(u32 client_id) {
    u32 size;

    size = ext_game_cmd.header.size;
    bswap_32(&size);
    int sender_seat = 0;
    TProtocol *proto = online_split_resolve_outbound_protocol(&game_cmd.header, (int)size, &sender_seat);
    const u32 sender_cid = online_split_is_in_game() ? (u32)online_split_seat_to_client(sender_seat)
                                                     : (u32)local_client_id;
    if (sender_cid == client_id) {
        dispatching_own_subcommand = 1;
        dispatch_6x_subcommand(&game_cmd.header);
        dispatching_own_subcommand = 0;
        return;
    }
    if (proto != NULL) {
        proto->send_pso_data_long2(client_id, game_cmd, size);
    }
}
