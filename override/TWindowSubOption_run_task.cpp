// sonar-override: psov3 .text:0x8027CCCC enhancement
// Handles "System Settings" (value 6) and "Players & Pads" (value 7) in the in-game Options menu by opening
// sonarlib's overlay and resuming the menu cleanly once closed.
#include "preburst_seam.h"

void TWindowSubOption::run_task() {
    s32 t;
    switch (state) {
    case STATE_INIT:
    case STATE_OPEN_MENU:
        if (value_window != NULL) {
            value_window->close();
            value_window = NULL;
        }
        menu->clear_flag_and_release();
        state = STATE_MENU;
    case STATE_MENU:
        if (menu->is_cancelled()) {
            parent->on_submenu_closed();
            state = STATE_CLOSED;
            break;
        }
        if (menu->is_decided()) {
            state = STATE_OPEN_VALUE_WINDOW;
        }
        break;
    case STATE_OPEN_VALUE_WINDOW:
        t = menu->get_selected_value();
        if (t == 6) {
            preburst_ui_open_settings();
            state = 6;
            break;
        }
        if (t == 7) {
            preburst_ui_open_players();
            state = 6;
            break;
        }
        value_window = create_option_value_window(t);
        state = STATE_VALUE_WINDOW;
    case STATE_VALUE_WINDOW:
        this->update_rumble_preview();
        apply_option_value();
        if (value_window->is_cancelled()) {
            state = STATE_OPEN_MENU;
        }
        break;
    case 6:
        if (preburst_ui_is_open() == 0) {
            state = 1;
        }
        break;
    }
}
