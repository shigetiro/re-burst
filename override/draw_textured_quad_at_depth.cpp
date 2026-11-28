// sonar-override: psov3 .text:0x803DEECC seam
// A screen quad at a depth, in the state begin_screen_draw set: the game's lines, its vertices drawn on the screen's
// seam (seam/screen.c).
#include "osp_seam.h"

void draw_textured_quad_at_depth(f32 *q, f32 depth) {
    u32 color = (u32)constant_material_color;
    f32 z = -1.0f / depth;
    f32 x0 = q[0] * z;
    f32 x1 = q[2] * z;
    f32 y0 = q[1] * z;
    f32 y1 = q[3] * z;
    osp_screen_vertex *v = osp_screen_begin(GX_QUADS, 4);
    if (v != NULL) {
        osp_screen_put(&v[0], x0, y0, z, color, q[4], q[5]);
        osp_screen_put(&v[1], x0, y1, z, color, q[4], q[7]);
        osp_screen_put(&v[2], x1, y1, z, color, q[6], q[7]);
        osp_screen_put(&v[3], x1, y0, z, color, q[6], q[5]);
    }
    osp_screen_end();
}
