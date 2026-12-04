// sonar-override: psov3 .text:0x803E256C seam
// The textured stages, set on the draws' seam (seam/screen.c). One: the texture of map 0 times the vertex color
// (GX_MODULATE), as one stage (preburst_draw_textured). Another count is GXSetNumTevStages' alone
// (preburst_draw_tev_counts, the generators' count kept); two set stage 0 as one does, and stage 1, the colour before
// plus the second channel's rasterized colour (GX_TEV_ADD of GX_CC_RASC and GX_CC_CPREV), has no mode on the Ninja
// kit's stages (sl_ninja_tev_mode) and is left unset, so it is not drawn. No caller passes another count than 1
// (setup_textured_vertex_format); the draws of a second stage set it on the TEV seams themselves (step 17j).
#include "preburst_seam.h"

void set_tev_stage_mode(s32 count) {
    s32 stages = count;
    if (stages == 1) {
        preburst_draw_textured(GX_TRUE);
        return;
    }
    preburst_draw_tev_counts(stages, -1);
    switch (stages) {
    case 2:
        preburst_draw_tev_stage(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0, GX_MODULATE);
        return;
    }
}
