// sonar-override: psov3 .text:0x8029EEAC seam
// A floor of the floor reflection (TFloorReflection, set as the scene sections' and models' setup when the area has
// one): the game's lines, its texture matrix 2 the reflection's projection as the game loads it, and its extra stage
// (the reflection's copy on map 2 in BLEND over the floor's colour, by texcoord 1 from the positions through texture
// matrix 2): GXSetTevOrder, GXSetTevOp and GXSetTexCoordGen2 go to the TEV seams (preburst_draw_tev_stage,
// preburst_draw_texgen), which the Ginja draws read under the render flag 0x80000 (seam/chunk.cpp). Nothing retires
// it: it is the floor reflection's seam.
#include "preburst_seam.h"

void setup_projection_texture(Vec *, Angle3 *, u32 flags) {
    GinjaMatrix mtx;
    f32 x;
    f32 y;
    f32 fov_y;
    if ((camera_ctrl_instance != NULL) && (reflection_texture_list != NULL)) {
        calc_projection_screen_offset(&x, &y);
        if (flags & 0x80) {
            push_matrix();
            fov_y = (f32)(reflection_angle_to_degrees * calc_camera_vertical_fov());
            const f32 aspect = preburst_view_capture_aspect(1.1333334f);
            if (TCameraCtrl::is_view_offset()) {
                preburst_view_capture_offset(&x, &y);
                C_MTXLightPerspective(mtx, fov_y, aspect, 0.5f, -0.5f, 0.5f - x, 0.5f - y);
            } else {
                C_MTXLightPerspective(mtx, fov_y, aspect, 0.5f, -0.5f, 0.5f, 0.5f);
            }
            PSMTXConcat(mtx, *current_matrix, *current_matrix);
            load_current_tex_matrix(2);
            pop_matrix();
            load_current_pos_matrix(2);
            preburst_draw_tev_stage(GX_TEVSTAGE1, GX_TEXCOORD1, GX_TEXMAP2, GX_COLOR0A0, GX_BLEND);
            preburst_draw_texgen(GX_TEXCOORD1, GX_TG_MTX3x4, GX_TG_POS, GX_TEXMTX2);
            model_render_flags |= 0x80000;
            set_ginja_post_tev_stage_count(1);
            set_ginja_post_texgen_count(1);
            set_global_effect_state(1);
        }
    }
}
