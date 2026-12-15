// sonar-override: psov3 .text:0x8024CDD0 change
// Online split-screen (12-slot-safe): map server client_id -> local viewport slot (0..3) when resolving split-screen
// window roots so non-zero and 12-slot client_ids render in their assigned viewport tile.
#include "online_split.h"

TObject *get_viewport_window_root(s32 viewport_index) {
    if (is_split_screen()) {
        s32 slot = viewport_index;
        if (online_split_is_in_game()) {
            slot = online_split_client_to_seat(viewport_index);
        }
        if (slot < 0 || slot >= 4) {
            slot = 0;
        }
        return TWindowCtrlMain::viewport_states[slot].window_root;
    }
    return TWindowCtrlMain::viewport_states[0].window_root;
}
