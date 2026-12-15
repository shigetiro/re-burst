// sonar-override: psov3 .text:0x801A5EC4 change
// Online split-screen: keep keyboard polling active during online split-screen so P1's keyboard chat bar
// (TWindowChat / seam/chat_bar.cpp) works seamlessly.
#include "pso/system/GameModeQueries.h"

void update_keyboard_input_frame() {
    hardware_keyboard_state.process_key_reports();
    if (!is_split_screen() || is_online()) {
        ControllerInputContext *keyboard = &controller_input_state.keyboard;
        keyboard->poll_key_state();
        update_button_hold_counters(keyboard);
    }
}
