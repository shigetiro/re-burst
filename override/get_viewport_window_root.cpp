// sonar-override: psov3 .text:0x8024CDD0 change
// Online split-screen (12-slot-safe): map active local server client_ids -> local viewport slot (0..3) while
// preserving the shared overlay roots (viewport_states[4] clip-out root and viewport_states[5] main root).
#include "online_split.h"

TObject *get_viewport_window_root(s32 viewport_index) {
    if (is_split_screen()) {
        if (online_split_is_in_game()) {
            const s32 seat = online_split_client_to_seat(viewport_index);
            if (seat >= 0 && seat < 4) {
                return TWindowCtrlMain::viewport_states[seat].window_root;
            }
        }
        if (viewport_index >= 0 && viewport_index < 6) {
            return TWindowCtrlMain::viewport_states[viewport_index].window_root;
        }
        return TWindowCtrlMain::viewport_states[0].window_root;
    }
    return TWindowCtrlMain::viewport_states[0].window_root;
}
