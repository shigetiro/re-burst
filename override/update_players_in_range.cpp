// sonar-override: psov3 .text:0x80307BE8 change
// Online split-screen: check warp-pad proximity only for local seats so remote players in other areas cannot block
// local split-screen floor warps.
#include "online_split.h"

void update_players_in_range(WarpPartyCheck *check) {
    TObjPlayer *player;
    s32 i;
    check->all_in_range = 1;
    check->any_in_range = 0;
    check->in_range_mask = 0;
    if (check->win != NULL) {
        if (online_split_is_in_game()) {
            const s32 count = online_split_seat_count();
            for (i = 0; i < 4; i++) {
                player = NULL;
                if (i < count) {
                    const s32 cid = online_split_seat_to_client(i);
                    if (cid >= 0) {
                        player = get_player_by_client_id(cid);
                    }
                }
                if (player != NULL) {
                    if ((get_current_floor() == player->get_floor()) &&
                        (xz_distance_squared(&player->position, &check->center) <= check->radius_sq)) {
                        check->win->advance_matching_entries(1, i);
                        check->in_range_mask |= 1 << i;
                        check->any_in_range = 1;
                    } else {
                        check->win->advance_matching_entries(0, i);
                        check->in_range_mask &= ~(1 << i);
                        check->all_in_range = 0;
                    }
                } else {
                    check->win->advance_matching_entries(0, i);
                }
            }
        } else {
            i = 0;
            do {
                player = get_player_by_client_id(i);
                if (player != NULL) {
                    if ((get_current_floor() == player->get_floor()) &&
                        (xz_distance_squared(&player->position, &check->center) <= check->radius_sq)) {
                        check->win->advance_matching_entries(1, i);
                        check->in_range_mask |= 1 << i;
                        check->any_in_range = 1;
                    } else {
                        check->win->advance_matching_entries(0, i);
                        check->in_range_mask &= ~(1 << i);
                        check->all_in_range = 0;
                    }
                } else {
                    check->win->advance_matching_entries(0, i);
                }
                i += 1;
            } while (i < 4);
        }
    }
    if (check->all_in_range == 0) {
        check->confirmed_mask = check->in_range_mask;
    }
}
