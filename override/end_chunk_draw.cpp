// sonar-override: psov3 .text:0x803E4468 seam
// The end of a chunk draw: the chunk draws' seam draws the tree on the Ninja kit (seam/chunk.cpp), then the game's
// lines, with the depth and alpha tests it restores sent to the draws' seam, as GXSetZCompLoc, GXSetZMode and
// set_chunk_alpha_compare_ref's GXSetAlphaCompare set them. The shadow pass's scene fog is turned on again after the
// tree is drawn, as the game's lines do, GXSetFog's registers being what the draws after it take (seam/lights.c).
#include "preburst_seam.h"

void end_chunk_draw(void) {
    preburst_chunk_close();
    if ((u32) (ginja_draw_flags & 2) != 0) {
        enable_scene_fog();
        apply_scene_fog();
    }
    pop_matrix();
    preburst_draw_early_depth(1);
    preburst_draw_depth(GX_TRUE, GX_LESS, GX_TRUE);
    preburst_draw_alpha_compare(GX_GREATER, 0, GX_AOP_AND, GX_ALWAYS, 0);
    if (player_chunk_draw_end_callback != NULL) {
        player_chunk_draw_end_callback();
    }
}
