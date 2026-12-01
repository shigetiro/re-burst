// sonar-override: psov3 .text:0x8022A81C interpolation
// The game's shadow walk, each object's render_shadows() marked as its own, as the draw walk marks render()
// (override/TObject_render_nodes.cpp). Everything else is the game's. Nothing in the decompilation retires it: the
// marks are the presenter's, which the console has not.
#include "preburst_seam.h"

void TObject::render_shadows_for_each_node() {
    for (TObject *child = this->m_down; child != NULL; child = child->m_next) {
        if (!(child->m_flags & DISALLOW_RENDER_SHADOWS)) {
            preburst_object_begin(child);
            child->render_shadows();
            preburst_object_end();
            child->render_shadows_for_each_node();
        }
    }
}
