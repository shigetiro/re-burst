// sonar-override: psov3 .text:0x803E4354 seam
// The start of a chunk draw, which the chunk draws' seam draws on the Ninja kit (seam/chunk.cpp): the game's lines but
// GX's. The vertex formats, the channel count, the identity position and normal matrices and the environment's texture
// matrix 4 are the kit's draw's own (sl_ninja_chunk_desc.environment, NULL being the one this sets), the shadow pass's
// fog is step 17f's (its flag is kept, GXSetFog is not called), and the early depth test goes to the draws' seam.
#include "preburst_seam.h"

void setup_model_draw_state(void *) {
    if ((u32) (ginja_draw_flags & 2) != 0) {
        disable_scene_fog();
    }
    chunk_previous_strip_flags = 0;
    chunk_strip_dirty_flags = -1;
    push_matrix();
    preburst_draw_early_depth(0);
}
