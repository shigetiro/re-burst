// sonar-override: psov3 .text:0x8026BB68 enhancement
// Replaces the defunct GameCube dial-up/modem Network Option and read-only Serial Number entries on the Title Options
// menu (in windowed play) with "Online & License" and "System Settings" for controller-friendly access to server
// presets, Hunter's License management, and sonarlib's settings overlay.
#include "preburst_seam.h"

TWindowMenu *TWindowOptionCtrl::create_menu() {
    TWindowMenu *menu;

    menu = create_window_menu_default(TWindowOptionCtrl::get_option_entry(206), 9);
    menu->add_text_entry(get_localized_text_entry(15, 0), 6, 3);
    menu->add_text_entry(get_localized_text_entry(15, 1), 6, 7);
    menu->add_text_entry(get_localized_text_entry(15, 2), 6, 5);
    menu->add_text_entry(get_localized_text_entry(15, 3), 6, 9);
    menu->add_text_entry(get_localized_text_entry(15, 4), 6, 11);
    if (preburst_ui_available() != 0) {
        menu->add_text_entry("Online & License", 6, 28);
        menu->add_text_entry("System Settings", 6, 29);
    } else {
        menu->add_text_entry(get_localized_text_entry(15, 5), 6, 16);
        menu->add_text_entry(get_localized_text_entry(15, 6), 6, 25);
    }
    menu->add_text_entry(get_localized_text_entry(15, 7), 6, 27);
    menu->update_layout_height(470.0f);
    menu->align_menu_entry_positions();
    return menu;
}
