// sonar-override: psov3 .text:0x8027CB84 enhancement
// Adds "Players & Pads" and "System Settings" entries to the in-game Pause -> Options menu in windowed play so
// controller players can open Players/Controllers setup or full settings without pressing F1.
#include "preburst_seam.h"

TWindowMenu *TWindowSubOption::create_option_menu_window() {
    TWindowMenu *titled_window_menu;
    const s32 show_gui = preburst_ui_available();

    titled_window_menu = create_titled_window_menu(
        get_window_layout_position(21), show_gui ? 8 : 6,
        TWindowSubStatusDisp::get_message_10(TEXT_MENU_OPTIONS_TITLE), client_id);
    if (!is_split_screen()) {
        titled_window_menu->add_text_entry(TWindowSubStatusDisp::get_message_10(TEXT_MENU_MAP_DIRECTION), 6,
                                           GAME_OPTION_MAP_DIRECTION);
    }
    titled_window_menu->add_text_entry(TWindowSubStatusDisp::get_message_10(TEXT_MENU_BUTTON_CONFIG), 6,
                                       GAME_OPTION_BUTTON_CONFIG);
    titled_window_menu->add_text_entry(TWindowSubStatusDisp::get_message_10(TEXT_MENU_CURSOR_POSITION), 6,
                                       GAME_OPTION_CURSOR_POSITION);
    titled_window_menu->add_text_entry(TWindowSubStatusDisp::get_message_10(TEXT_MENU_MESSAGE_SPEED), 6,
                                       GAME_OPTION_MESSAGE_SPEED);
    titled_window_menu->add_text_entry(TWindowSubStatusDisp::get_message_10(TEXT_MENU_RUMBLE), 6, GAME_OPTION_RUMBLE);
    if (!is_split_screen()) {
        titled_window_menu->add_text_entry(TWindowSubStatusDisp::get_message_10(TEXT_MENU_AUTO_DISCONNECT), 6,
                                           GAME_OPTION_AUTO_DISCONNECT);
    }
    if (show_gui) {
        titled_window_menu->add_text_entry("Players & Pads", 6, 7);
        titled_window_menu->add_text_entry("System Settings", 6, 6);
    }
    titled_window_menu->set_flag70_bit10();
    titled_window_menu->update_layout_height(195.0f);
    titled_window_menu->align_menu_entry_positions();
    titled_window_menu->set_depth(get_main_menu_layer_depth(parent, 0));
    return titled_window_menu;
}
