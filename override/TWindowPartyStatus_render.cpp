// sonar-override: psov3 .text:0x8030C1BC seam
// A party member's status window, the game's lines, its draws anchored by where the game's layout places the party's
// windows (seam/screen.c, preburst_draw_anchor_window): the layout's point 0xAB, where the constructor puts each, at
// the windows' size. One anchor for every member, wherever each rests, keeps the column of them in register at any UI
// scale; on a display wider than the console's frame they keep to the display's top left.
#include "preburst_seam.h"

void TWindowPartyStatus::render() {
    WindowDrawContext *ctx;
    const NJS_POINT2 *party = get_window_layout_position(0xAB);
    const f32 position[2] = {party->x, party->y};
    preburst_draw_anchor_window(position, party_status_window_params.size);
    ctx = draw_default_entry();
    draw_background(ctx);
    draw_visible_window_entries(this, &this->entry_list, ctx);
    preburst_draw_anchor(0);
}
