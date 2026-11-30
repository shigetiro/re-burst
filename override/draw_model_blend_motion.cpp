// sonar-override: psov3 .text:0x803E4A94 seam
// A chunk object's tree drawn by a blend of two motions, on the Ninja kit (seam/chunk.cpp): the draw opens on the tree's
// binding under the motion walk before the game's walk, whose leaf hands each node's matrix to the seam, and
// end_chunk_draw draws it.
#include "preburst_seam.h"
#include "pso/render/RenderSbssGlobals.h"

void draw_model_blend_motion(NJS_OBJECT *model, NJS_MOTION_LINK *motion, f32 blend_factor) {
    preburst_chunk_open(model, PREBURST_CHUNK_MOTION, *current_matrix);
    setup_model_draw_state(model);
    draw_blend_motion_tree(model, motion, blend_factor, draw_chunk_vertices_cached);
    end_chunk_draw();
}
