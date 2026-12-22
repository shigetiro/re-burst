// SPDX-License-Identifier: GPL-3.0-or-later
// The in-game pause/start menu's teal viewport border lines and bottom-left rounded corner (draw_menu_backdrop_gradients
// in TWindowCtrlMain.cpp), a port setting on by default. When disabled, override/draw_menu_backdrop_gradients.cpp skips
// the two untextured 0x00EDFF draw_color_lines calls and the matching 16x16 corner quad framing the 3D viewport
// (team-osp/re-burst#11), while keeping the scanlines customizable via texture packs.
#include "preburst_seam.h"

#include <sonar/settings.h>

namespace {

// port.ingame_menu_lines, or none before preburst_ingame_menu_lines_register, as in unit tests alone.
sl_setting ingame_menu_lines;

} // namespace

extern "C" int32_t preburst_ingame_menu_lines_register(void) {
    sl_setting_desc desc = {SL_SIZE(sl_setting_desc)};
    desc.key = "port.ingame_menu_lines";
    desc.type = SL_SETTING_BOOL;
    desc.apply = SL_SETTING_APPLY_FRAME;
    desc.label = "Show in-game menu lines";
    desc.help = "Draws the teal border lines framing the 3D viewport in the in-game menu. Turn off when using custom "
                "UI themes or texture packs.";
    desc.default_int = 1;
    return (int32_t)sl_settings_register(&desc, &ingame_menu_lines);
}

extern "C" int32_t preburst_ingame_menu_lines(void) {
    if (ingame_menu_lines.id == 0) {
        return 1;
    }
    return sl_settings_get_bool(ingame_menu_lines) ? 1 : 0;
}
