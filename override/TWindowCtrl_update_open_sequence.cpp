// sonar-override: psov3 .text:0x8024C024 change
// Online split-screen (12-slot-safe): reveal TWindowCtrlPlayer instances by mapping open_step -> local seat client_id
// so non-zero server slots animate open properly.
#include "online_split.h"

void TWindowCtrl::update_open_sequence() {
    if (is_split_screen()) {
        if (open_step < 4 && tick == split_open_times[open_step]) {
            s32 cid = open_step;
            if (online_split_is_in_game()) {
                cid = online_split_seat_to_client(open_step);
            }
            if (cid >= 0 && cid < CLIENT_SLOT_COUNT && players[cid] != NULL) {
                players[cid]->clear_update_suspension();
            }
            open_step++;
        }
    } else {
        if (open_step < ARRAY_COUNT(simple_status) && tick == open_times[open_step]) {
            if (simple_status[open_step] != NULL) {
                simple_status[open_step]->clear_update_suspension();
                update_party_status_rows();
                simple_status[open_step]->tween_ticks = 0;
            }
            open_step++;
        }
    }
    if (tick > 30000) {
        tick -= 10000;
    }
    tick++;
}
