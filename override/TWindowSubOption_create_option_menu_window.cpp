// sonar-override: psov3 .text:0x8027CB84 enhancement
// Adds a "System Settings" entry to the in-game Pause -> Options menu in windowed play so controller players can open,
// navigate, and close sonarlib's settings overlay without pressing F1.
#include "preburst_seam.h"

TWindowMenu *TWindowSubOption::create_option_menu_window() {
    TWindowMenu *titled_window_menu;
    const s32 show_gui = preburst_ui_available();

    titled_window_menu = create_titled_window_menu(get_window_layout_position(21), show_gui ? 7 : 6,
                                                   TWindowSubStatusDisp::get_message_10(42), client_id);
    if (!is_split_screen()) {
        titled_window_menu->add_text_entry((TWindowSubStatusDisp::get_message_10(102)), 6, 0);
    }
    titled_window_menu->add_text_entry((TWindowSubStatusDisp::get_message_10(103)), 6, 1);
    titled_window_menu->add_text_entry((TWindowSubStatusDisp::get_message_10(104)), 6, 2);
    titled_window_menu->add_text_entry((TWindowSubStatusDisp::get_message_10(105)), 6, 3);
    titled_window_menu->add_text_entry((TWindowSubStatusDisp::get_message_10(106)), 6, 4);
    if (!is_split_screen()) {
        titled_window_menu->add_text_entry((TWindowSubStatusDisp::get_message_10(110)), 6, 5);
    }
    if (show_gui) {
        titled_window_menu->add_text_entry("System Settings", 6, 6);
    }
    titled_window_menu->set_flag70_bit10();
    titled_window_menu->update_layout_height(195.0f);
    titled_window_menu->align_menu_entry_positions();
    titled_window_menu->set_depth(get_main_menu_layer_depth((u8 *)parent, 0));
    return titled_window_menu;
}
