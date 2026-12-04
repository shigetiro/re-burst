// sonar-override: psov3 .text:0x803DBDE8 seam
// A Ginja material's alpha test: GXSetAlphaCompare's values handed to the draws' seam (preburst_draw_alpha_compare).
#include "preburst_seam.h"

void ginja_set_alpha_compare(u8 ref) {
    preburst_draw_alpha_compare(GX_GREATER, ref, GX_AOP_AND, GX_ALWAYS, 0);
}
