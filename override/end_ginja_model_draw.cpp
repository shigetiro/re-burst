// sonar-override: psov3 .text:0x803DC6F4 seam
// The end of a Ginja draw: the game's lines, with the depth and alpha tests it resets sent to the draws' seam
// (seam/screen.c), as GXSetZCompLoc, GXSetZMode and ginja_set_alpha_compare's GXSetAlphaCompare set them. The Ginja
// draws' seam drew the tree at its entry point's close (seam/chunk.cpp). The fog's lines are the game's (step 17f).
#include "preburst_seam.h"

void end_ginja_model_draw(void) {
    if ((u32) (ginja_draw_flags & 2) != 0) {
        enable_scene_fog();
        apply_scene_fog();
    }
    if ((u32) (model_render_flags & 1) == 0) {
        preburst_draw_early_depth(1);
        preburst_draw_depth(GX_TRUE, GX_LESS, GX_TRUE);
        preburst_draw_alpha_compare(GX_GREATER, 0, GX_AOP_AND, GX_ALWAYS, 0);
        if (ginja_draw_end_callback != NULL) {
            ginja_draw_end_callback();
        }
    }
}
