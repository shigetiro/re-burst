// sonar-override: psov3 .text:0x80141404 seam
// GXInit's red swap back in table 1 and stage 0 unswapped, recorded for the draws (seam/screen.c).
#include "preburst_seam.h"

void init_tev_swap() {
    preburst_draw_swap_table(GX_TEV_SWAP1, GX_CH_RED, GX_CH_RED, GX_CH_RED, GX_CH_ALPHA);
    preburst_draw_swap_mode(GX_TEV_SWAP0, GX_TEV_SWAP0);
}
