// sonar-override: psov3 .text:0x803DBBA8 seam
// A Ginja record's vertex format, which GX kept: no seam reads it. Only the records' walk reaches it
// (apply_ginja_material_params, from draw_ginja_model_lists), which the draws' seam replaced: the Ginja draws compile
// each record's state into the kit's model at import (step 17b) and draw it from there (seam/chunk.cpp), so no run
// reaches these lines. The record's stages and texture coordinates never go to the draws' TEV store either: the Ginja
// draws read that store as the extra stages a seam adds to a model (render flag 0x80000).
#include "preburst_seam.h"

void ginja_set_vertex_format(u32 format, u32 changed) {
    (void)format, (void)changed;
}
