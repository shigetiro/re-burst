// sonar-override: psov3 .text:0x8024CC8C change
// Online split-screen (12-slot-safe): map active local server client_ids -> local viewport slot (0..3) while
// preserving viewport_states[4..5] (clip-out and main overlay states).
#include "online_split.h"

WindowControlState *get_window_control_state(s32 viewport_index) {
    if (is_split_screen()) {
        if (online_split_is_in_game()) {
            const s32 seat = online_split_client_to_seat(viewport_index);
            if (seat >= 0 && seat < 4) {
                return &TWindowCtrlMain::viewport_states[seat];
            }
        }
        if (viewport_index >= 0 && viewport_index < 6) {
            return &TWindowCtrlMain::viewport_states[viewport_index];
        }
        return &TWindowCtrlMain::viewport_states[0];
    }
    return TWindowCtrlMain::viewport_states;
}
