// sonar-override: psov3 .text:0x803DB3C4 seam
// The queued models drawn: the game's lines, each model's texture matrix 4 to the draws' seam's store
// (preburst_draw_texture_matrix), without GXSetCurrentMtx: the Ginja draws take their model's matrix at its leaf
// (seam/chunk.cpp), so no draw reads which position matrix is current. The queue's seams queue nothing
// (queue_model_draw_matrix, flush_model_draw_queue), so no run reaches these lines.
#include "preburst_seam.h"

void draw_queued_models(u32 count) {
    u32 i;
    for (i = 0; i < count; i++) {
        if (model_render_flags & 0x100000) {
            preburst_draw_texture_matrix(GX_TEXMTX4, model_draw_queue_texture_matrices[i], GX_MTX3x4);
        }
        model_draw_queue_state.draw(model_draw_queue_state.models[i]);
    }
}
