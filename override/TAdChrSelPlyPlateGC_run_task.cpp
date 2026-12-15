// sonar-override: psov3 .text:0x802C6AC8 enhancement
// Never freeze Player 1 input in Multi Mode when fewer than 2 controllers are connected, never trap the active
// cursor on a disconnected slot, and suppress plate input while the Players overlay is open or closing.
#include "preburst_seam.h"

void TAdChrSelPlyPlateGC::run_task() {
    u32 i;
    u32 j;
    u32 k;
    if (!TAdMultiPlyChrSelectGC::is_controller_connected(TAdMultiPlyChrSelectGC::get_clamped_cursor()) &&
        (ready_count < TAdMultiPlyChrSelectGC::count_ready() ||
         (TAdMultiPlyChrSelectGC::select_mode == 0 &&
          TAdMultiPlyChrSelectGC::count_selected_slots() < TAdMultiPlyChrSelectGC::count_ready()))) {
        multi_ply_chr_select_active_player = find_active_slot();
        switch (TAdMultiPlyChrSelectGC::select_mode) {
        case 1:
            break;
        case 0: {
            u32 buf[2];
            find_first_open_cell(buf);
            cursor_col = buf[1] - 1;
            sel[multi_ply_chr_select_active_player][cursor_col] = buf[0] - 1;
            break;
        }
        }
    }
    if (!TAdMultiPlyChrSelectGC::is_controller_connected(0) || preburst_coop_ui_suppressed() != 0) {
        accepting_input = 0;
    } else {
        accepting_input = 1;
    }
    if (accepting_input != 0) {
        switch (TAdMultiPlyChrSelectGC::select_mode) {
        case 0:
            handle_dpad_input();
            if (TAdMultiPlyChrSelectGC::get_clamped_cursor() == 3 && is_multiplayer_character_slot_selected(3)) {
                s32 n = TAdMultiPlyChrSelectGC::count_ready();
                if (TAdMultiPlyChrSelectGC::count_selected_slots() < n) {
                    multi_ply_chr_select_active_player = find_active_slot();
                }
            }
            break;
        case 1:
            update_option_cursor();
            break;
        }
    }
    confirm_pressed = 0;
    if (accepting_input != 0) {
        for (i = 0; i < ARRAY_COUNT(controller_physical_port_bank.controllers); i++) {
            if (test_pressed_buttons_packed(&controller_physical_port_bank.controllers[i], BUTTON_START) &&
                TAdMultiPlyChrSelectGC::count_selected_slots() > 0) {
                confirm_pressed = 1;
            }
        }
    }
    for (k = 0; k < ARRAY_COUNT(cursor_alpha); k++) {
        for (j = 0; j < ARRAY_COUNT(cursor_alpha[0]); j++) {
            cursor_alpha[k][j] -= 0x16;
            if (cursor_alpha[k][j] < 0) {
                cursor_alpha[k][j] = 0;
            }
        }
    }
    cursor_alpha[sel[multi_ply_chr_select_active_player][cursor_col]][cursor_col] = 0xFF;
    for (i = 0; i < ARRAY_COUNT(cursor_color); i++) {
        for (j = 0; j < ARRAY_COUNT(cursor_color[0]); j++) {
            cursor_color[i][j] = (cursor_alpha[i][j] << 24) | 0xFFFFFF;
        }
    }
    if (ready != 0) {
        selection = 0;
        ready = 0;
    }
    ready_count = TAdMultiPlyChrSelectGC::count_ready();
}
