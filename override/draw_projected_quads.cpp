// sonar-override: psov3 .text:0x803E2BCC seam
// A strip of projected colored vertices, in the state its caller set: the game's lines, its vertices drawn on the
// screen's seam (seam/screen.c).
#include "preburst_seam.h"

void draw_projected_quads(ProjectedVertex *vertices, s32 n) {
    s32 i;
    f32 one;
    preburst_screen_vertex *v = preburst_screen_begin(GX_TRIANGLESTRIP, n);
    one = -1.0f;
    for (i = 0; v != NULL && i != n; i++, v++) {
        f32 x;
        f32 y;
        f32 w;
        u32 c;
        w = one / vertices->z;
        y = vertices->y * w;
        x = vertices->x * w;
        c = vertices->color;
        preburst_screen_put(v, x, y, w, ((c & 0xFFFFFF) << 8) | ((c & 0xFF000000) >> 24), 0.0f, 0.0f);
        vertices++;
    }
    preburst_screen_end();
}
