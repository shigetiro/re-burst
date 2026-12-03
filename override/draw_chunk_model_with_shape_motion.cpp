// sonar-override: psov3 .text:0x803E4B54 seam
// A chunk object's tree drawn by a motion and a shape motion, whose vertices the game moves, on the Ninja kit
// (seam/chunk.cpp, step 17g): the draw opens on the tree's binding under the motion walk with the morph the shape
// motion makes of it, at the frame's weights, and the game's walk hands each node's matrix to the seam, as a motion's
// draw does. A tree whose shape motion makes no morph takes the game's own path (preburst_chunk_counts.shape_trees).
// The motion's frame and length go with the draw (preburst_draw_motion), so a loop's wrap never blends backward.
#include "preburst_seam.h"
#include "pso/render/RenderSbssGlobals.h"

void draw_chunk_model_with_shape_motion(NJS_OBJECT *child, NJS_MOTION *motion, NJS_MOTION *shape, f32 frame) {
    preburst_chunk_open_shape(child, shape, frame, *current_matrix);
    if (motion != NULL)
        preburst_draw_motion(frame, motion->nbFrame);
    setup_model_draw_state(child);
    draw_shape_motion_tree(child, motion, shape, frame, draw_chunk_vertices_cached);
    end_chunk_draw();
}
