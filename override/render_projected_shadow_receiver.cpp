// sonar-override: psov3 .text:0x80083914 seam
// A receiver of the shadow map: the game's lines, its texture matrix 0 loaded as the game loads it, and its extra
// stage (the shadow map on map 1 in DECAL over the model's colour, by texcoord 1 from the positions through texture
// matrix 0): GXSetTevOrder, GXSetTevOp and GXSetTexCoordGen2 go to the TEV seams (preburst_draw_tev_stage,
// preburst_draw_texgen), which the Ginja draws read under the render flag 0x80000 (seam/chunk.cpp). Nothing retires
// it: it is the receivers' seam.
#include "preburst_seam.h"

void render_projected_shadow_receiver(const f32 *pos, const s32 *ang) {
    GC_Mtx mtx;
    f32 top;
    f32 left;
    if (!is_split_screen() && is_shadow_pass_active()) {
        push_identity_matrix_ps();
        translate_current_matrix_ps(0.0f, 0.0f, -15000.0f);
        rotate_current_matrix_x_ps(0x3800);
        translate_current_matrix_ps(-shadow_light_position.x, -shadow_light_position.y, -shadow_light_position.z);
        translate_current_matrix_ps(pos[0], pos[1], pos[2]);
        rotate_matrix_by_node_angles(ang, 1);
        top = 2.1f;
        left = -2.1f;
        C_MTXLightFrustum(mtx, -top, top, left, -left, 500.0f, 0.5f, 0.5f, 0.5f, 0.5f);
        PSMTXConcat(mtx, *current_matrix, *current_matrix);
        load_current_tex_matrix(0);
        pop_matrix();
        load_current_pos_matrix(0);
        preburst_draw_tev_stage(GX_TEVSTAGE1, GX_TEXCOORD1, GX_TEXMAP1, GX_COLOR0A0, GX_DECAL);
        preburst_draw_texgen(GX_TEXCOORD1, GX_TG_MTX3x4, GX_TG_POS, GX_TEXMTX0);
        model_render_flags |= 0x80000;
        set_ginja_post_tev_stage_count(1);
        set_ginja_post_texgen_count(1);
    }
}
