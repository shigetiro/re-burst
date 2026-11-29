// sonar-override: psov3 .text:0x80270514 seam
// The player's status window in split screen (create_status_window), the game's lines, its draws anchored by where
// the game placed the window (seam/screen.c, preburst_draw_anchor_window): on a display wider than the console's frame
// the status at the top left keeps to the display's corner. Outside split screen the status is TWindowStatus's.
#include "preburst_seam.h"

void TWindowSimpleStatus::render() {
    WindowDrawContext *ctx;
    preburst_draw_anchor_window(target_position, target_size);
    ctx = draw_default_entry();
    draw_background(ctx);
    draw_visible_window_entries(this, &this->entry_list, ctx);
    preburst_draw_anchor(0);
}
