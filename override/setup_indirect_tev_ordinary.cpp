// sonar-override: psov3 .text:0x802A8448 seam
// An indirect lookup's setup: the sampler's texture of the control's list at map 5, read at the vertices' coordinates
// (GX_TEXCOORD0), its texels, times half, offsetting the coordinates of stage 1 (with second) or stage 0. GX's indirect
// calls go to the TEV seams (preburst_draw_indirect_stages, preburst_draw_indirect, preburst_draw_tev_indirect,
// preburst_draw_indirect_matrix), which the strip's draw reads (seam/screen.c); the texture is bound as the game binds
// it.
// GXSetTevIndWarp(stage, GX_INDTEXSTAGE0, GX_FALSE, GX_FALSE, GX_ITM_0) is GXSetTevIndirect's use with GX_ITF_8, no
// bias, matrix 0 and no wrap, as the SDK makes it (GXBump.c).
// Nothing retires it: it is the indirect lookup's seam.
#include "preburst_seam.h"

void setup_indirect_tev_ordinary(TEffIndirectCtrl *ctrl, s32 sampler, s32 scale, s32 second) {
    GXIndTexScale scales[5] = { GX_ITS_1, GX_ITS_2, GX_ITS_4, GX_ITS_8, GX_ITS_16 };
    f32 m0[2][3];
    f32 m1[2][3];
    preburst_draw_indirect_stages(1);
    preburst_draw_indirect(GX_INDTEXSTAGE0, GX_TEXCOORD0, GX_TEXMAP5, scales[(u8)scale], scales[(u8)scale]);
    if (second != 0) {
        static s32 shift = -2;
        static s32 unused = 0;
        static f32 k = 0.5f;
        preburst_draw_tev_indirect(GX_TEVSTAGE1, GX_INDTEXSTAGE0, GX_ITF_8, GX_ITB_NONE, GX_ITM_0, GX_ITW_OFF,
                                   GX_ITW_OFF, GX_FALSE, GX_FALSE, GX_ITBA_OFF);
        m0[0][0] = k;
        m0[0][1] = 0.0f;
        m0[0][2] = 0.0f;
        m0[1][0] = 0.0f;
        m0[1][1] = k;
        m0[1][2] = 0.0f;
        preburst_draw_indirect_matrix(GX_ITM_0, m0, (s8)shift);
    } else {
        preburst_draw_tev_indirect(GX_TEVSTAGE0, GX_INDTEXSTAGE0, GX_ITF_8, GX_ITB_NONE, GX_ITM_0, GX_ITW_OFF,
                                   GX_ITW_OFF, GX_FALSE, GX_FALSE, GX_ITBA_OFF);
        m1[0][0] = 0.5f;
        m1[0][1] = 0.0f;
        m1[0][2] = 0.0f;
        m1[1][0] = 0.0f;
        m1[1][1] = 0.5f;
        m1[1][2] = 0.0f;
        preburst_draw_indirect_matrix(GX_ITM_0, m1, 1);
    }
    set_texture_list(ctrl->texture_list);
    load_list_texture(0, sampler, sampler, 5);
}
