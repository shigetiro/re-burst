// sonar-override: psov3 .text:0x80271280 seam
// The player's status window outside split screen (create_status_window), the game's lines, its draws anchored by
// where the game placed the window (seam/screen.c, preburst_draw_anchor_window): on a display wider than the
// console's frame the status at the top left keeps to the display's corner. Split screen's is TWindowSimpleStatus's.
#include "preburst_seam.h"

void TWindowStatus::render() {
    TWindowLayoutNumber *entry = static_cast<TWindowLayoutNumber *>(get_array_entry(0xE));
    WindowDrawContext *ctx;
    preburst_draw_anchor_window(target_position, target_size);
    entry->calc_size();
    entry->x = 0.5f * entry->width + 68.0f;
    ctx = draw_default_entry();
    draw_background(ctx);
    draw_visible_window_entries(this, &entry_list, ctx);
    preburst_draw_anchor(0);
}
