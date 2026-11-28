// sonar-override: psov3 .text:0x801E317C seam
// The scissor of a tile's rectangle or of the whole frame: the game's lines, the scissor recorded for the draws
// (seam/screen.c).
#include "osp_seam.h"

void set_viewport_scissor(int mode, const TileRect *r) {
    f32 adj;
    f32 x;
    f32 y;
    f32 ox;
    f32 w;
    f32 h;
    f32 oy;
    if (mode == 2) {
        x = 32.0f * r->x0;
        y = 32.0f * r->y0;
        w = 32.0f * (r->x1 - r->x0);
        h = 32.0f * (1.0f + (r->y1 - r->y0));
        if (h >= 480.0f) {
            h = 480.0f;
        }
        if (w >= 640.0f) {
            w = 640.0f;
        }
        ox = viewport_scissor_origin_x - 320.0f;
        oy = camera_viewport_center_y - 240.0f;
        if (oy >= 0.0f) {
            adj = -oy;
            oy = 0.0f;
        }
        osp_draw_scissor(x - ox, y + adj, w, h - oy);
    } else {
        osp_draw_scissor(0, 0, 640, 480);
    }
}
