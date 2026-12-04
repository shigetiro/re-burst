// sonar-override: psov3 .text:0x803E1D1C seam
// The current matrix loaded as a position matrix: to the draws' seam (preburst_draw_position_matrix) when the slot is
// GX_PNMTX0, the one the draws on the seams are drawn through (draw_queued_models alone makes another current, and
// sets GX_PNMTX0 back). The other slots (the indirect effects' and the reflection's GX_PNMTX2) are read by no draw on
// the seams: the Ginja draws take their model's matrix at its leaf (seam/chunk.cpp).
#include "preburst_seam.h"

void load_current_pos_matrix(s32 index) {
    if (gx_pos_mtx_index_table[index] == GX_PNMTX0) {
        preburst_draw_position_matrix(*current_matrix);
    }
}
