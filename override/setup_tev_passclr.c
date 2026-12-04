// sonar-override: psov3 .text:0x803E39A0 seam
// A chunk strip's untextured stage: one stage of the vertex color alone (GX_PASSCLR) and no generator, GX's calls
// handed to the draws' seam in their own values (preburst_draw_tev_counts, preburst_draw_tev_stage).
#include "preburst_seam.h"

void setup_tev_passclr(void) {
    preburst_draw_tev_counts(1, 0);
    preburst_draw_tev_stage(GX_TEVSTAGE0, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR0A0, GX_PASSCLR);
}
