// sonar-override: psov3 .text:0x80307B70 change
// Online split-screen: resolve the warp-confirming player from local seat bits rather than assuming client_id 0..3.
#include "online_split.h"

s32 WarpPartyCheck::find_active_player() {
    u32 present_mask;
    s32 client;
    TObjPlayer *player;

    if (all_in_range != 0) {
        present_mask = confirmed_mask & in_range_mask;
        if (online_split_is_in_game()) {
            const s32 count = online_split_seat_count();
            for (s32 s = 0; s < count; s++) {
                if (!((present_mask >> s) & 1)) {
                    const s32 cid = online_split_seat_to_client(s);
                    if (cid >= 0 && (player = get_player_by_client_id(cid)) != NULL) {
                        return player->get_entity_id();
                    }
                }
            }
            const s32 cid0 = online_split_seat_to_client(0);
            if (cid0 >= 0 && (player = get_player_by_client_id(cid0)) != NULL) {
                return player->get_entity_id();
            }
            return 0;
        }
        for (client = 0; client < 4; client++) {
            if (!((present_mask >> client) & 1) && (player = get_player_by_client_id(client)) != NULL) {
                return player->get_entity_id();
            }
        }
    }
    return 0;
}
