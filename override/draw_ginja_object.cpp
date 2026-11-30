// sonar-override: psov3 .text:0x803DB470 seam
// A Ginja object's tree drawn as it lies, on the Ninja kit (seam/chunk.cpp): the draw opens on the tree's binding under
// the static walk through Ginja's queue, the game's walk hands each node to the queue's seam, and the draw closes when
// the walk's queue is flushed, before the end callback and the fog's lines (step 17f).
#include "preburst_seam.h"
#include "pso/render/RenderSbssGlobals.h"

void draw_ginja_object(NJS_OBJECT *child) {
    prepare_ginja_model();
    init_model_draw_queue(draw_ginja_model_lists);
    preburst_ginja_open(child, PREBURST_CHUNK_STATIC | PREBURST_GINJA_QUEUED, *current_matrix);
    traverse_model_node_tree(child, queue_model_draw_current_matrix);
    flush_model_draw_queue();
    preburst_ginja_close();
    if (ginja_draw_end_callback != NULL) {
        ginja_draw_end_callback();
    }
    if ((u32) (ginja_draw_flags & 2) != 0U) {
        enable_scene_fog();
        apply_scene_fog();
    }
}
