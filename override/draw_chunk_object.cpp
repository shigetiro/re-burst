// sonar-override: psov3 .text:0x803E46BC seam
// A chunk object's tree drawn as it lies, on the Ninja kit (seam/chunk.cpp): the draw opens on the tree's binding under
// the static walk before the game's walk, whose leaf hands each node's matrix to the seam, and end_chunk_draw draws it.
#include "preburst_seam.h"
#include "pso/render/RenderSbssGlobals.h"

void draw_chunk_object(NJS_OBJECT *child) {
    preburst_chunk_open(child, PREBURST_CHUNK_STATIC, *current_matrix);
    setup_model_draw_state(child);
    transform_chunk_object_tree(child, draw_chunk_vertices_cached);
    end_chunk_draw();
}
