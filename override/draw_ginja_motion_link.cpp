// sonar-override: psov3 .text:0x801E2CCC seam
// A Ginja tree drawn between two motions, on the Ninja kit (seam/chunk.cpp): the draw opens on the tree's binding
// under the motion walk, render_model_tree's leaf, draw_ginja_model_lists, hands each node to the seam, and the draw
// closes before end_ginja_model_draw.
#include "preburst_seam.h"
#include "pso/render/RenderSbssGlobals.h"

void draw_ginja_motion_link(NJS_OBJECT *model, NJS_MOTION_LINK *link, f32 frame) {
    bind_motion_blend_channels(link, frame);
    ModelDrawContext *g = model_draw_context;
    g->draw = draw_ginja_model_lists;
    prepare_ginja_model();
    preburst_ginja_open(model, PREBURST_CHUNK_MOTION, *current_matrix);
    render_model_tree(model);
    preburst_ginja_close();
    end_ginja_model_draw();
}
