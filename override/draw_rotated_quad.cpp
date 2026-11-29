// sonar-override: psov3 .text:0x803DF00C seam
// A screen quad by a corner and two edges, in the state begin_screen_draw set: the game's lines, its vertices drawn on
// the screen's seam (seam/screen.c).
#include "preburst_seam.h"

void draw_rotated_quad(f32 *q) {
    f32 z = -1.0f / q[2];
    u32 color = (u32)constant_material_color;
    f32 y0, x0, u0, v0;
    f32 x1, y1, u1, v1;
    f32 x3, y3, u3, v3;
    preburst_screen_vertex *v = preburst_screen_begin(GX_QUADS, 4);
    if (v == NULL) {
        preburst_screen_end();
        return;
    }
    x0 = q[0] * z;
    y0 = q[1] * z;
    u0 = q[8];
    v0 = q[9];
    preburst_screen_put(&v[0], x0, y0, z, color, u0, v0);
    x1 = x0 + q[3] * z;
    y1 = y0 + q[4] * z;
    u1 = u0 + q[10];
    v1 = v0 + q[11];
    preburst_screen_put(&v[1], x1, y1, z, color, u1, v1);
    x1 = x1 + q[5] * z;
    y1 = y1 + q[6] * z;
    u1 = u1 + q[12];
    v1 = v1 + q[13];
    preburst_screen_put(&v[2], x1, y1, z, color, u1, v1);
    y3 = y0 + q[6] * z;
    x3 = x0 + q[5] * z;
    v3 = v0 + q[13];
    u3 = u0 + q[12];
    preburst_screen_put(&v[3], x3, y3, z, color, u3, v3);
    preburst_screen_end();
}
