// sonar-override: psov3 .text:0x8026BB68 enhancement
// Replaces the defunct GameCube dial-up/modem Network Option and read-only Serial Number entries on the Title Options
// menu (in windowed play) with "Players & Controllers", "Online & License", and "System Settings" for
// controller-friendly access to co-op seating/presets, server presets, Hunter's License, and sonarlib settings.
#include "preburst_seam.h"

TWindowMenu *TWindowOptionCtrl::create_menu() {
    TWindowMenu *menu;

    menu = create_window_menu_default(get_option_entry(206), 10);
    menu->add_text_entry(get_localized_text_entry(TEXT_GROUP_OPTIONS, TEXT_OPTIONS_LANGUAGE), 6, STATE_OPEN_LANGUAGE);
    menu->add_text_entry(get_localized_text_entry(TEXT_GROUP_OPTIONS, TEXT_OPTIONS_SOUND), 6, STATE_OPEN_SOUND);
    menu->add_text_entry(get_localized_text_entry(TEXT_GROUP_OPTIONS, TEXT_OPTIONS_BGM_TEST), 6, STATE_OPEN_BGM_TEST);
    menu->add_text_entry(get_localized_text_entry(TEXT_GROUP_OPTIONS, TEXT_OPTIONS_SOUND_BALANCE), 6,
                         STATE_OPEN_SOUND_BALANCE);
    menu->add_text_entry(get_localized_text_entry(TEXT_GROUP_OPTIONS, TEXT_OPTIONS_SNAPSHOT), 6,
                         STATE_CHECK_SNAPSHOT_FILE);
    if (preburst_ui_available() != 0) {
        menu->add_text_entry("Players & Controllers", 6, 31);
        menu->add_text_entry("Online & License", 6, 28);
        menu->add_text_entry("System Settings", 6, 29);
    } else {
        menu->add_text_entry(get_localized_text_entry(TEXT_GROUP_OPTIONS, TEXT_OPTIONS_NETWORK_OPTION), 6,
                             STATE_OPEN_NETWORK_OPTION);
        menu->add_text_entry(
            get_localized_text_entry(TEXT_GROUP_OPTIONS, TEXT_OPTIONS_SERIAL_NUMBER_ACCESS_KEY_PASSWORD), 6,
            STATE_OPEN_SERIAL_INFO);
    }
    menu->add_text_entry(get_localized_text_entry(TEXT_GROUP_OPTIONS, TEXT_OPTIONS_END), 6, STATE_END);
    menu->update_layout_height(470.0f);
    menu->align_menu_entry_positions();
    return menu;
}
