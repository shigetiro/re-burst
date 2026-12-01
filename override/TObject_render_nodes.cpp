// sonar-override: psov3 .text:0x8022A87C interpolation
// The game's draw walk, each object's render() marked as its own (seam/objects.cpp, preburst_object_begin): every draw
// it makes on the kits takes the object's identity, so the presenter blends it with that object's draw of the last
// tick whatever else the frame drew before it. Its children are their own objects, walked after its end. Everything
// else is the game's. Nothing in the decompilation retires it: the marks are the presenter's, which the console has
// not.
#include "preburst_seam.h"

void TObject::render_nodes() {
    for (TObject *child = this->m_down; child != NULL; child = child->m_next) {
        if (!(child->m_flags & DISALLOW_RENDER)) {
            preburst_object_begin(child);
            child->render();
            preburst_object_end();
            child->render_nodes();
        }
    }
}
