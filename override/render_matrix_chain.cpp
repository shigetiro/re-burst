// sonar-override: psov3 .text:0x801E2E34 seam
// draw_ginja_motion's walk: each node's model is drawn by the model draw context with the current matrix, which the
// Ginja draws' seam (seam/chunk.cpp) takes at the leaf, draw_ginja_model_lists, so no matrix is loaded and no normal
// matrix inverted. A tree with a model the game writes draws with the values written (seam/chunk.cpp, step 17g).
// Everything else is the game's.
void render_matrix_chain(NJS_OBJECT *model) {
    NJS_OBJECT *node;

    node = model;
    do {
        push_matrix();
        compose_motion_node_matrix(node);
        if (model_node_callback != NULL) {
            model_node_callback(node);
        }
        if ((node->model != NULL) && !(node->evalflags & NJD_EVAL_HIDE)) {
            model_draw_context->draw(node->model);
        }
        if (node->child != NULL) {
            render_matrix_chain(node->child);
        }
        pop_matrix();
        node = node->sibling;
    } while (node != NULL);
}
