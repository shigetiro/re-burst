// sonar-override: psov3 .text:0x801BAB1C change
// Online split-screen: fan out 6x21 inter-level warp across all local seats whenever any local player initiates a
// floor warp so every local client transitions floors in lockstep on the server.
#include "online_split.h"

void send_6x21_inter_level_warp(TObjPlayer *player, s32 floor) {
    if (online_split_is_in_game() && player != NULL && !player->is_remotely_controlled() &&
        online_split_is_local_client(player->get_entity_id())) {
        online_split_send_floor_warp_companions((u16)floor);
        return;
    }
    if (player == 0 || !player->is_remotely_controlled()) {
        G_InterLevelWarp_6x21 m;
        m.init();
        m.header.client_id = player->get_entity_id();
        m.floor = floor;
        m.send();
    }
}
