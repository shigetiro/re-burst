// sonar-override: psov3 .text:0x803DBC74 seam
// A Ginja record's TEV stage, its order and operation, which GX kept: no seam reads them. Only the records' walk
// reaches it (apply_ginja_material_params, from draw_ginja_model_lists), which the draws' seam replaced: the Ginja
// draws compile each record's state into the kit's model at import (step 17b) and draw it from there (seam/chunk.cpp),
// so no run reaches these lines. The record's stages and texture coordinates never go to the draws' TEV store either:
// the Ginja draws read that store as the extra stages a seam adds to a model (render flag 0x80000).
#include "preburst_seam.h"

void set_ginja_tev_order(u32 parameter, u32 changed) {
    (void)parameter, (void)changed;
}
