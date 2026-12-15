// sonar-override: psov3 .text:0x8019CCF0 change
// Online split-screen: check is_controls_locked() only on local seats rather than slots 0..3 so remote players cannot
// disable local floor warps.
#include "online_split.h"

s32 TObjAreaWarp::is_warp_enabled() {
    if (is_split_screen_active() == 1) {
        if (online_split_is_in_game()) {
            const s32 count = online_split_seat_count();
            for (s32 s = 0; s < count; s++) {
                const s32 cid = online_split_seat_to_client(s);
                if (cid >= 0) {
                    TObjPlayer *player = get_player_by_client_id(cid);
                    if ((player != NULL) && player->is_controls_locked()) {
                        return 0;
                    }
                }
            }
        } else {
            for (s32 i = 0; i < 4; i++) {
                TObjPlayer *player = get_player_by_client_id(i);
                if ((player != NULL) && player->is_controls_locked()) {
                    return 0;
                }
            }
        }
    }
    return TObjWarpBase::is_warp_enabled();
}
