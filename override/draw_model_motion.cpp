// sonar-override: psov3 .text:0x803E4AF4 seam
// A chunk object's tree drawn by a motion, on the Ninja kit (seam/chunk.cpp): the draw opens on the tree's binding under
// the motion walk before the game's walk, whose leaf hands each node's matrix to the seam, and end_chunk_draw draws it.
// The motion's frame and length go with the draw (preburst_draw_motion), so a loop's wrap never blends backward.
#include "preburst_seam.h"
#include "pso/render/RenderSbssGlobals.h"

void draw_model_motion(NJS_OBJECT *model, NJS_MOTION *motion, f32 frame) {
    preburst_chunk_open(model, PREBURST_CHUNK_MOTION, *current_matrix);
    preburst_draw_motion(frame, motion->nbFrame);
    setup_model_draw_state(model);
    draw_motion_tree(model, motion, frame, draw_chunk_vertices_cached);
    end_chunk_draw();
}
