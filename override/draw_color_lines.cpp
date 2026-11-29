// sonar-override: psov3 .text:0x801E3330 seam
// The screen's colored lines, last vertex first: the game's lines, its vertices drawn on the screen's seam
// (seam/screen.c). Its line width is GX's, which the seam leaves out: core's lines are one pixel wide.
#include "preburst_seam.h"

void draw_color_lines(ColorLineList *l, s32 count, s32 flags, f32 scale) {
    u32 c;
    preburst_screen_vertex *v;
    load_screen_space_matrix();
    if (flags & 4) {
        setup_blended_color_draw();
    } else {
        setup_opaque_color_draw();
    }
    if (flags & 0x10) {
        v = preburst_screen_begin(GX_LINESTRIP, count);
    } else {
        v = preburst_screen_begin(GX_LINES, count);
    }
    while (v != NULL && count > 0) {
        count--;
        c = l->colors[count];
        preburst_screen_put(v, scale * l->verts[count].x, scale * l->verts[count].y, scale, (c << 8) | (c >> 24), 0.0f,
                            0.0f);
        v++;
    }
    preburst_screen_end();
    draw_2d_stub();
}
