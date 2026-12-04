// sonar-override: psov3 .text:0x801F9228 seam
// The radar's scissor, its box at the frame's centre or the whole frame: the game's lines, the scissor recorded for the
// draws (seam/screen.c). Each value converts to unsigned as the console's code converts it, through CodeWarrior's
// runtime. Nothing retires it: it is the draws' seam.
#include "preburst_seam.h"

#include <sonar/legacy/runtime.h>

void TRaderMapCore::set_view_scissor(int mode, const RadarScissorRect *rect) {
    u32 w;
    u32 h;
    u32 y;
    if (mode == 2) {
        w = __cvt_fp2unsigned(32.0f * (rect->x1 - rect->x0));
        h = __cvt_fp2unsigned(32.0f * (rect->y1 - rect->y0));
        y = __cvt_fp2unsigned(FUSED_SUB_MUL(240.0f, 0.5f, h));
        preburst_draw_scissor(__cvt_fp2unsigned(__fnmsubs(0.5f, w, 320.0f)), y, w, h);
    } else {
        preburst_draw_scissor(0, 0, 640, 480);
    }
}
