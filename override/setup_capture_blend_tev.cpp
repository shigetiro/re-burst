// sonar-override: psov3 .text:0x80083594 seam
// The second TEV stage of a refracting particle: the scene's capture (shared_capture_texture_list, at map 1) through
// coordinates projected from the positions by texture matrix 0 (load_projected_texture_matrix), blended over the first
// stage by the vertex color (GX_BLEND). GXSetTevOrder, GXSetTevOp and set_tex_coord_gen's GXSetTexCoordGen2 go to the
// TEV seams (preburst_draw_tev_stage, preburst_draw_texgen), which the strip's draw reads (seam/screen.c); the
// capture's texture is bound as the game binds it. Nothing retires it: it is the capture's TEV seam.
#include "preburst_seam.h"

void setup_capture_blend_tev() {
    if (!is_split_screen()) {
        preburst_draw_tev_stage(GX_TEVSTAGE1, GX_TEXCOORD1, GX_TEXMAP1, GX_COLOR0A0, GX_BLEND);
        preburst_draw_texgen(GX_TEXCOORD1, GX_TG_MTX3x4, GX_TG_POS, GX_TEXMTX0);
        set_texture_list(&shared_capture_texture_list);
        load_list_texture(0, 0, 0, 1);
        model_render_flags |= 0x80000;
        set_ginja_post_tev_stage_count(1);
        set_ginja_post_texgen_count(1);
    }
}
