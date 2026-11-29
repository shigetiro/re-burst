// sonar-override: psov3 .text:0x80243DC0 seam
// The action palette, the game's lines, its draws anchored by where the game placed it (seam/screen.c,
// preburst_draw_anchor_window): on a display wider than the console's frame the palette at the bottom right keeps to
// the display's corner.
#include "preburst_seam.h"

void TWindowActionPalette::render() {
    preburst_draw_anchor_window(target_position, target_size);
    WindowDrawContext *context = setup_window_draw_context((f32 *)&scale);
    draw_visible_window_entries(
        this,
        reinterpret_cast<const WindowLayoutEntries *>(&entry_list),
        context);
    draw_frame(context);
    preburst_draw_anchor(0);
}
