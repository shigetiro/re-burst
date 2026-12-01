// sonar-override: psov3 .text:0x801E2DE4 seam
// A Ginja tree drawn under a motion, on the Ninja kit (seam/chunk.cpp): the draw opens on the tree's binding under the
// motion walk, render_matrix_chain's leaf, draw_ginja_model_lists, hands each node to the seam, and the draw closes
// before end_ginja_model_draw.
// The motion's frame and length go with the draw (preburst_draw_motion), so a loop's wrap never blends backward.
#include "preburst_seam.h"
#include "pso/render/RenderSbssGlobals.h"

void draw_ginja_motion(NJS_OBJECT *model, NJS_MOTION *motion, f32 frame) {
    ModelDrawContext *g;
    bind_motion_context(motion, frame);
    g = model_draw_context;
    g->draw = draw_ginja_model_lists;
    prepare_ginja_model();
    preburst_ginja_open(model, PREBURST_CHUNK_MOTION, *current_matrix);
    preburst_draw_motion(frame, motion->nbFrame);
    render_matrix_chain(model);
    preburst_ginja_close();
    end_ginja_model_draw();
}
