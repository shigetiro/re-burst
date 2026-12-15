// sonar-override: psov3 .text:0x8019C988 change
// Online split-screen: suppress HUD slots and fan out 6x21 floor warp across all local seats on server/leader-forced
// 6x94 inter-level warps.
#include "online_split.h"

void handle_6x94_inter_level_warp(game_subcommand *subcommand) {
    G_InterLevelWarp_6x94 *packet = static_cast<G_InterLevelWarp_6x94 *>(subcommand);
    bswap_6x94_inter_level_warp(packet);
    if (packet->floor != get_current_floor()) {
        floor_transition_state.set_next_floor(packet->floor, get_floor_map_terrain(packet->floor));
        request_area_change();
        if (online_split_is_in_game()) {
            const s32 count = online_split_seat_count();
            for (s32 s = 0; s < count; s++) {
                const s32 cid = online_split_seat_to_client(s);
                if (cid >= 0) {
                    TWindowCtrl::suppress_slot(cid);
                }
            }
        } else {
            TWindowCtrl::suppress_slot(local_client_id);
        }
        send_inter_level_warp_all(floor_transition_state.get_next_floor());
        TObjPlayer *p = get_player_by_client_id(local_client_id);
        if (p != 0) {
            send_6x21_inter_level_warp(p, floor_transition_state.get_next_floor());
        }
    }
}
