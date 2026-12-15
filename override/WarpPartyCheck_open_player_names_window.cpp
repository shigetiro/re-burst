// sonar-override: psov3 .text:0x80307D00 change
// Online split-screen: list only local seats in WarpPartyCheck's player-names window so remote party members on
// other floors do not appear in or block local split-screen warp pads.
#include "online_split.h"

void WarpPartyCheck::open_player_names_window() {
    s32 i;
    TObjPlayer *p;
    if (win != 0) {
        win->close();
        win = 0;
    }
    win = create_check_box_window_on_layer(get_window_layout_position(90), &player_names_window_pos, local_client_id);
    if (win != 0) {
        win->disable_input();
        win->set_close_flag();
        if (online_split_is_in_game()) {
            const s32 count = online_split_seat_count();
            for (i = 0; i < ARRAY_COUNT(names); i++) {
                p = NULL;
                if (i < count) {
                    const s32 cid = online_split_seat_to_client(i);
                    if (cid >= 0) {
                        p = get_player_by_client_id(cid);
                    }
                }
                if (p != NULL) {
                    strncpy(names[i], p->appearance.name, sizeof(names[i]) - 1);
                    names[i][sizeof(names[i]) - 1] = 0;
                    win->dispatch_without_flags(names[i], i);
                } else {
                    names[i][0] = 0;
                    win->dispatch_without_flags(names[i], i);
                }
            }
            return;
        }
        for (i = 0; i < ARRAY_COUNT(names); i++) {
            p = get_player_by_client_id(i);
            if (p != NULL) {
                strncpy(names[i], p->appearance.name, sizeof(names[i]) - 1);
                names[i][sizeof(names[i]) - 1] = 0;
                win->dispatch_without_flags(names[i], i);
            } else {
                names[i][0] = 0;
                win->dispatch_without_flags(names[i], i);
            }
        }
    }
}
