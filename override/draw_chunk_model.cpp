// sonar-override: psov3 .text:0x803E4684 seam
// One chunk model drawn alone, on the Ninja kit (seam/chunk.cpp): the draw opens on the model's binding under the
// model walk, the leaf hands its matrix to the seam, and end_chunk_draw draws it.
#include "preburst_seam.h"

void draw_chunk_model(void *model) {
    preburst_chunk_open(model, PREBURST_CHUNK_MODEL, *current_matrix);
    setup_model_draw_state(model);
    draw_chunk_vertices_cached(model);
    end_chunk_draw();
}
