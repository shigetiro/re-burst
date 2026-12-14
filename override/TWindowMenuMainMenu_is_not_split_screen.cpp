// sonar-override: psov3 .text:0x802ADCD8 seam
// Whether the main menu's column joins the player's status above it into one frame, as the console draws it outside a
// split screen: its height (set_target_y), its frame (draw_frame) and where its rows begin (setup_content_frame) read
// it. The menus are sized apart from the HUD at any UI scale but the game's own (seam/windows.cpp), so the column
// joins the status only where both are drawn at one scale (preburst_windows_menu_joins_hud), and elsewhere stands in
// its own frame, as in a split screen's tile. Nothing retires it: it is the menus' seam.
#include "preburst_seam.h"

s32 TWindowMenuMainMenu::is_not_split_screen() {
    return !is_split_screen() && preburst_windows_menu_joins_hud();
}
