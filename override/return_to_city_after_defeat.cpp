// sonar-override: psov3 .text:0x8026D18C change
// Online split-screen: return all local seats to Pioneer 2 medical center together on party wipe, sending 6x21 floor 0
// for every local client.
#include "online_split.h"

void return_to_city_after_defeat(TObject *) {
    if ((TLobby::connection_lost != 1) && ((s32)TWindowReturnCity::client_scan_index < 4)) {
        if (online_split_is_in_game()) {
            const s32 count = online_split_seat_count();
            for (s32 s = 0; s < count; s++) {
                const s32 cid = online_split_seat_to_client(s);
                if (cid >= 0) {
                    TObjPlayer *p = get_player_by_client_id(cid);
                    if (p != NULL && !p->is_remotely_controlled()) {
                        ActiveSeatScope scope(s);
                        p->prepare_hospital_return();
                    }
                }
            }
        } else {
            TObjPlayer *player = get_player_by_client_id(TWindowReturnCity::client_scan_index);
            if (player != NULL) {
                player->prepare_hospital_return();
            }
        }
        floor_transition_state.set_next_floor(0, get_floor_map_terrain(0));
        request_area_change();
        send_inter_level_warp_all(floor_transition_state.get_next_floor());
        TWindowReturnCity::client_scan_index = 4;
    }
}
