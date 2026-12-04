// sonar-override: psov3 .text:0x803E3B38 seam
// A chunk strip's alpha test: fragments with alpha over ref kept, GXSetAlphaCompare's values handed to the draws' seam
// (preburst_draw_alpha_compare).
#include "preburst_seam.h"

void set_chunk_alpha_compare_ref(u8 ref) {
    preburst_draw_alpha_compare(GX_GREATER, ref, GX_AOP_AND, GX_ALWAYS, 0);
}
