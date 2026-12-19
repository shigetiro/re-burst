// sonar-override: psov3 .text:0x8033E988 seam
// An indirect effect's model (TIndirectEffectDrawTask::render, the 0x400 sections' warped glass and water): the game's
// lines, its texture matrix 2 the frame's projection as the game loads it, and its extra stage (the scene's capture
// on map 2 in DECAL, by texcoord 1 from the positions through texture matrix 2, warped by the indirect stage its
// recipe set): GXSetTevOrder, GXSetTevOp and GXSetTexCoordGen2 go to the TEV seams (preburst_draw_tev_stage,
// preburst_draw_texgen), which the Ginja draws read under the render flag 0x80000 (seam/chunk.cpp). Nothing retires
// it: it is the indirect effects' seam.
#include "preburst_seam.h"

void TIndirectEffectDrawTask::setup_projection_tex_matrix() {
    GinjaMatrix mtx;
    f32 offset_x;
    f32 offset_y;
    f32 fovY;
    if (camera_ctrl_instance != NULL) {
        push_matrix();
        calc_projection_screen_offset(&offset_x, &offset_y);
        fovY = ANGLE_TO_DEGREES * calc_camera_vertical_fov();
        const f32 aspect = preburst_view_capture_aspect(1.1333334f);
        if (TCameraCtrl::is_view_offset()) {
            preburst_view_capture_offset(&offset_x, &offset_y);
            C_MTXLightPerspective(mtx, fovY, aspect, 0.5f, -0.5f, 0.5f - offset_x, 0.5f - offset_y);
        } else {
            C_MTXLightPerspective(mtx, fovY, aspect, 0.5f, -0.5f, 0.5f, 0.5f);
        }
        PSMTXConcat(mtx, *current_matrix, *current_matrix);
        load_current_tex_matrix(2);
        pop_matrix();
        load_current_pos_matrix(2);
        preburst_draw_tev_stage(GX_TEVSTAGE1, GX_TEXCOORD1, GX_TEXMAP2, GX_COLOR0A0, GX_DECAL);
        preburst_draw_texgen(GX_TEXCOORD1, GX_TG_MTX3x4, GX_TG_POS, GX_TEXMTX2);
        model_render_flags |= 0x80000;
        set_ginja_post_tev_stage_count(1);
        set_ginja_post_texgen_count(1);
        set_global_effect_state(1);
    }
}
