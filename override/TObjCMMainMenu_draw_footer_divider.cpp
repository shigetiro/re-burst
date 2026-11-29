// sonar-override: psov3 .text:0x80297DB8 seam
// The character maker's main menu's footer line under Cancel and Confirm, the game's lines, its two quads marked as the
// game's 2D whose content reaches the frame's edges (seam/screen.c, preburst_draw_kind): on a display wider than the
// console's frame the line's end at the frame's right edge reaches the display's, and its start at 275 stays.
#include "preburst_seam.h"

void TObjCMMainMenu::draw_footer_divider() {
    ColorLineList prim;
    u32 cols[4];
    f32 s = TObjCMMainMenu::get_scale();
    f32 top = 416.0f * s;
    f32 bot = top + 3.0f * s;
    u32 *src;
    ColorLineVertex *q;
    s32 i;
    s32 j;
    prim.tex = NULL;
    prim.count = 4;
    preburst_draw_kind(PREBURST_KIND_EDGES);
    for (i = 0; i < 2; i++) {
        q = footer_divider_vertices[i];
        src = footer_divider_colors[i];
        q[1].y = top;
        q[0].y = top;
        q[3].y = bot;
        q[2].y = bot;
        for (j = 0; j < 4; j++) {
            u32 c = src[j];
            cols[j] = (c & 0x00FFFFFF) | ((u32)((f32)(c >> 24) * reveal) << 24);
        }
        prim.colors = cols;
        prim.verts = q;
        prim.draw_strip_swap_color(4, 6, -1.8125f);
    }
    preburst_draw_kind(0);
}
