// sonar-override: psov3 .text:0x802A8140 seam
// The end of an indirect lookup: the stage's coordinates direct again and no indirect stage, GXSetTevDirect's and
// GXSetNumIndStages' on the TEV seams (preburst_draw_tev_direct, preburst_draw_indirect_stages), which the strip's draw
// reads (seam/screen.c). Nothing retires it: it is the indirect lookup's seam.
#include "preburst_seam.h"

void disable_indirect_tev(TEffIndirect *effect, s32 direct) {
    if (direct != 0) {
        preburst_draw_tev_direct(GX_TEVSTAGE1);
    } else {
        preburst_draw_tev_direct(GX_TEVSTAGE0);
    }
    preburst_draw_indirect_stages(0);
    set_ginja_post_texgen_count(0);
}
