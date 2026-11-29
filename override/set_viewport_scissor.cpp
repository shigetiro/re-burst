// sonar-override: psov3 .text:0x801E317C seam
// The scissor of a tile's rectangle or of the whole frame: the game's lines, the scissor recorded for the draws
// (seam/screen.c). Each value converts to unsigned as the console's code converts it, through CodeWarrior's runtime: a
// left edge before the frame's, below 0, is 0, where the host's own conversion is undefined and gives -140 for -140.8.
// With the screen's centre above the frame's, as before a view is applied, the original leaves adj unset; it then held
// its caller's f31, which the port cannot know, so here it is 0, which moves nothing. Found by ./preburst sanitize.
#include "preburst_seam.h"

#include <sonar/legacy/runtime.h>

void set_viewport_scissor(int mode, const TileRect *r) {
    f32 adj = 0.0f;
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
        preburst_draw_scissor(__cvt_fp2unsigned(x - ox), __cvt_fp2unsigned(y + adj), __cvt_fp2unsigned(w),
                              __cvt_fp2unsigned(h - oy));
    } else {
        preburst_draw_scissor(0, 0, 640, 480);
    }
}
