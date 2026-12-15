// sonar-override: psov3 .text:0x8024CC8C change
// Online split-screen (12-slot-safe): map server client_id -> local viewport slot (0..3) when resolving split-screen
// WindowControlState entries.
#include "online_split.h"

WindowControlState *get_window_control_state(s32 viewport_index) {
    if (is_split_screen()) {
        s32 slot = viewport_index;
        if (online_split_is_in_game()) {
            slot = online_split_client_to_seat(viewport_index);
        }
        if (slot < 0 || slot >= 4) {
            slot = 0;
        }
        return &TWindowCtrlMain::viewport_states[slot];
    }
    return TWindowCtrlMain::viewport_states;
}
