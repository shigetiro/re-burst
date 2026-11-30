// sonar-override: psov3 .text:0x803E4B54 seam
// A chunk object's tree drawn by a motion and a shape motion, whose vertices the game moves: it opens a draw the chunk
// draws' seam leaves to the game's own path (seam/chunk.cpp, preburst_chunk_counts.shape_trees) until step 17g draws it.
#include "preburst_seam.h"
#include "pso/render/RenderSbssGlobals.h"

void draw_chunk_model_with_shape_motion(NJS_OBJECT *child, NJS_MOTION *motion, NJS_MOTION *shape, f32 frame) {
    preburst_chunk_open(child, PREBURST_CHUNK_SHAPE, *current_matrix);
    setup_model_draw_state(child);
    draw_shape_motion_tree(child, motion, shape, frame, draw_chunk_vertices_cached);
    end_chunk_draw();
}
