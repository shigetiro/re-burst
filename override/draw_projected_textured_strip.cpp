// sonar-override: psov3 .text:0x803E2D70 seam
// A strip of projected textured vertices, in the state its caller set (begin_screen_textured_draw): the game's lines,
// its vertices drawn on the screen's seam (seam/screen.c).
#include "preburst_seam.h"

void draw_projected_textured_strip(ProjectedStripVertex *vertices, s32 count) {
    f32 inv;
    u32 c;
    preburst_screen_vertex *v = preburst_screen_begin(GX_TRIANGLESTRIP, count);
    for (; v != NULL && count > 0; count--, v++) {
        inv = -1.0f / vertices->w;
        c = vertices->color;
        preburst_screen_put(v, vertices->x * inv, vertices->y * inv, inv,
                            ((c & 0xFFFFFF) << 8) | ((c & 0xFF000000) >> 24), vertices->u, vertices->v);
        vertices++;
    }
    preburst_screen_end();
}
