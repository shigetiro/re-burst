// sonar-override: psov3 .text:0x80141598 seam
// The game's cull, recorded for the draws (seam/screen.c).
#include "preburst_seam.h"

void set_cull_back() {
    preburst_draw_cull(GX_CULL_BACK);
}
