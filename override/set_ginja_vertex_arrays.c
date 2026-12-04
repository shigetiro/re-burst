// sonar-override: psov3 .text:0x803DC3BC seam
// A Ginja model's vertex arrays, which GX kept: no seam reads them. Only draw_ginja_model_lists calls it, which the
// draws' seam replaced: the Ginja draws compile each model's vertices into the kit's model at import (step 17b) and
// draw it from there (seam/chunk.cpp), so no run reaches these lines.
#include "preburst_seam.h"

void set_ginja_vertex_arrays(GinjaVertexArray *array) {
    (void)array;
}
