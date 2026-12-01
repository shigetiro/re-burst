// sonar-override: psov3 .text:0x803E256C seam
// The textured stages: one, the texture times the vertex color (GX_MODULATE), recorded for the draws (seam/screen.c).
// No caller passes another count (pso-15's census): the game's lines for them stay on GX's stubs, which log when
// reached. The draws of a second stage set it on the TEV seams themselves (preburst_draw_tev_counts, step 17j).
#include "preburst_seam.h"

void set_tev_stage_mode(s32 count) {
    s32 stages = count;
    if (stages == 1) {
        preburst_draw_textured(GX_TRUE);
        return;
    }
    GXSetNumTevStages(stages);
    switch (stages) {
    case 2:
        GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
        GXSetTevOrder(GX_TEVSTAGE1, GX_TEXCOORD_NULL, GX_TEXMAP_NULL, GX_COLOR1A1);
        GXSetTevOp(GX_TEVSTAGE0, GX_MODULATE);
        GXSetTevColorOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
        GXSetTevColorIn(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_RASC, GX_CC_ONE, GX_CC_CPREV);
        return;
    }
}
