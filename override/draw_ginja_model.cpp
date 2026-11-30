// sonar-override: psov3 .text:0x803DB510 seam
// One Ginja model drawn under the current matrix, on the Ninja kit (seam/chunk.cpp): the draw opens on the model's own
// binding, draw_ginja_model_lists hands the model to the seam, and the draw closes before end_ginja_model_draw.
#include "preburst_seam.h"
#include "pso/render/RenderSbssGlobals.h"

void draw_ginja_model(void *model) {
    load_ginja_model_matrices(0);
    prepare_ginja_model();
    preburst_ginja_open(model, PREBURST_CHUNK_MODEL, *current_matrix);
    draw_ginja_model_lists(model);
    preburst_ginja_close();
    end_ginja_model_draw();
}
