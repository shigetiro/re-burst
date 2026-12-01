// sonar-override: psov3 .text:0x803DC894 seam
// A Ginja tree drawn under a motion, on the Ninja kit (seam/chunk.cpp): the draw opens on the tree's binding under the
// motion walk through Ginja's queue, the game's walk hands each node to the queue's seam, and the draw closes when the
// queue is flushed, before the end callback.
// The motion's frame and length go with the draw (preburst_draw_motion), so a loop's wrap never blends backward.
#include "preburst_seam.h"
#include "pso/render/RenderSbssGlobals.h"

void draw_ginja_model_with_motion(NJS_OBJECT *model, NJS_MOTION *motion, f32 frame) {
    bind_motion_context(motion, frame);
    model_draw_context->draw = draw_ginja_model_lists;
    prepare_ginja_model();
    init_model_draw_queue(draw_ginja_model_lists);
    preburst_ginja_open(model, PREBURST_CHUNK_MOTION | PREBURST_GINJA_QUEUED, *current_matrix);
    preburst_draw_motion(frame, motion->nbFrame);
    draw_ginja_motion_node_tree(model);
    flush_model_draw_queue();
    preburst_ginja_close();
    if (ginja_draw_end_callback != NULL) {
        ginja_draw_end_callback();
    }
}
