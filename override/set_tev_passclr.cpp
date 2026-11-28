// sonar-override: psov3 .text:0x803E2528 seam
// The one stage of the vertex color alone (GX_PASSCLR), recorded for the draws (seam/screen.c).
#include "osp_seam.h"

void set_tev_passclr() {
    osp_draw_textured(GX_FALSE);
}
