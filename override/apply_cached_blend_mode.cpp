// sonar-override: psov3 .text:0x803DCD38 seam
// The draw context's blend factors: the game's lines, the blend mode recorded for the draws (seam/screen.c).
#include "preburst_seam.h"

void apply_cached_blend_mode(s32 enable_blend) {
    u32 v = current_render_context->blend_mode;
    int src = cached_blend_factor_table[(v & 0xE0000000) >> 29];
    int dst = cached_blend_factor_table[(v & 0x1C000000) >> 26];
    if (enable_blend != 0) {
        preburst_draw_blend(GX_BM_BLEND, src, dst, GX_LO_CLEAR);
    } else {
        preburst_draw_blend(GX_BM_NONE, src, dst, GX_LO_CLEAR);
    }
}
