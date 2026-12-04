// sonar-override: psov3 .text:0x803E2528 seam
// The one stage of the vertex color alone (GX_PASSCLR), recorded for the draws (seam/screen.c).
#include "preburst_seam.h"

void set_tev_passclr(void) {
    preburst_draw_textured(GX_FALSE);
}
