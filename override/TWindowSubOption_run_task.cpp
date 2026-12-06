// sonar-override: psov3 .text:0x8027CCCC enhancement
// Handles the "System Settings" option (value 6) in the in-game Options menu by opening sonarlib's settings overlay
// and resuming the menu cleanly once closed.
#include "preburst_seam.h"

void TWindowSubOption::run_task() {
    s32 t;
    switch (state) {
    case 0:
    case 1:
        if (value_window != 0U) {
            value_window->close();
            value_window = 0U;
        }
        menu->clear_flag_and_release();
        state = 2;
    case 2:
        if (menu->is_cancelled()) {
            parent->on_submenu_closed();
            state = 5;
            break;
        }
        if (menu->is_decided()) {
            state = 3;
        }
        break;
    case 3:
        t = menu->get_selected_value();
        if (t == 6) {
            preburst_ui_open_settings();
            state = 6;
            break;
        }
        value_window = create_option_value_window(t);
        state = 4;
    case 4:
        this->update_photon_selection();
        update_quest_board_card_flags();
        if (value_window->is_cancelled()) {
            state = 1;
        }
        break;
    case 6:
        if (preburst_ui_is_open() == 0) {
            state = 1;
        }
        break;
    }
}
