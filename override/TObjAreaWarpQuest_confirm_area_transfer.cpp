// sonar-override: psov3 .text:0x8019C05C change
// Online split-screen: assign quest warp entrance_id to all local seats before fanning out 6x21 floor warp.
#include "online_split.h"

void TObjAreaWarpQuest::confirm_area_transfer(TObjPlayer *player) {
    s32 i;
    TObjPlayer *p;
    floor_transition_state.set_next_floor(dest_floor, get_floor_map_terrain(dest_floor));
    request_area_change();
    if (player != 0 && player_set_id > 1) {
        player->set_entrance_id(player_set_id);
    }
    if (player_set_id > 1) {
        if (online_split_is_in_game()) {
            const s32 count = online_split_seat_count();
            for (s32 s = 0; s < count; s++) {
                const s32 cid = online_split_seat_to_client(s);
                if (cid >= 0) {
                    p = get_player_by_client_id(cid);
                    if (p != NULL && !p->is_remotely_controlled()) {
                        p->set_entrance_id(player_set_id);
                    }
                }
            }
        }
        for (i = 0; i < 4; i++) {
            p = get_player_by_client_id(i);
            if (p != 0 && p->is_local_npc() && p->get_npc_controller() != NO_ENTITY_ID) {
                p->set_entrance_id(player_set_id);
            }
        }
    }
    send_inter_level_warp_all(floor_transition_state.get_next_floor());
    send_6x21_inter_level_warp(player, floor_transition_state.get_next_floor());
}
