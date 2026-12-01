// sonar-override: psov3 .text:0x8022A7B4 interpolation
// The game's walk of the draws an object deferred (DEFER_RENDER), each object's render() marked as its own, as the
// draw walk marks it (override/TObject_render_nodes.cpp). Everything else is the game's. Nothing in the decompilation
// retires it: the marks are the presenter's, which the console has not.
#include "preburst_seam.h"

void TObject::render_deferred_nodes() {
    for (TObject *child = this->m_down; child != NULL; child = child->m_next) {
        if (child->m_flags & DEFER_RENDER) {
            preburst_object_begin(child);
            child->render();
            preburst_object_end();
            child->clear_render_deferred();
        }
        child->render_deferred_nodes();
    }
}
