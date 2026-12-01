// sonar-override: psov3 .text:0x80083B8C seam
// The shadow pass's end: the game's lines, its copy of the casters to the shadow map's texels (GXCopyTex into an IA4
// image, clearing what it copied to the copy clear the game sets) handed to the shadow pass's views (seam/view.c) as
// a copy into the shadow map's copy target, and the scene's viewport, scissor and projection recorded for the draws
// (seam/screen.c) and kept in GX's state. The copy filter's lines are not kept: the copy has no filter here, as the
// game sets it, and nothing reads the one the game restores. Nothing retires it: it is the shadow pass's seam.
#include "preburst_seam.h"

void end_shadow_map_pass() {
    if (!is_split_screen() && is_shadow_pass_active() && (camera_ctrl_instance != NULL)) {
        pop_matrix();
        pop_matrix();
        GXColor clear = {0, 0, 0, 0};
        set_cull_none();
        GXSetCopyClear(clear, 0xFFFFFF);
        preburst_view_shadow_end(shadow_map_texture_list.textures->texture->surface->header.pixels, 256, 256,
                                 GX_TF_IA4);
        GXSetViewport(0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f);
        preburst_draw_viewport(0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f);
        preburst_draw_scissor(0, 0, 640, 480);
        GXSetProjection(scene_projection_state.matrix, GX_PERSPECTIVE);
        preburst_draw_projection(scene_projection_state.matrix, GX_FALSE);
        set_light_ambient_color(0.3f, 0.3f, 0.3f);
        submit_light0(0, 1);
        load_gx_light_slot(0);
        set_ginja_draw_flags(0);
        TCameraCtrl::restore_saved_view();
    }
}
