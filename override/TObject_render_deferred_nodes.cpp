// sonar-override: psov3 .text:0x8022A7B4 interpolation
// The game's walk of the draws an object deferred (DEFER_RENDER), each object's render() marked as its own, as the
// draw walk marks it (override/TObject_render_nodes.cpp), and drawn through the draw distance's seam
// (seam/preburst_seam.h, The draw distance), as that walk draws it: a child is drawn where its DEFER_RENDER flag is
// set, which its first render set (TObject::defer_render), the game's flag for the game and, where that render drew
// for the drawing otherwise than the game earlier in the frame, the drawing's flag for the drawing. Everything else is
// the game's. Its kind is the identity's, as the draw walk's. Nothing in the decompilation retires it: the marks are
// the presenter's and the draw distance the port's, which the console has not.
#include "preburst_seam.h"

namespace {

void render_deferred(void *object) {
    TObject *child = static_cast<TObject *>(object);
    child->render();
    child->clear_render_deferred();
}

} // namespace

void TObject::render_deferred_nodes() {
    for (TObject *child = this->m_down; child != NULL; child = child->m_next) {
        u16 drawn = child->m_flags;
        preburst_distance_drawn(child, &child->m_flags, &drawn, sizeof drawn);
        const int game = (child->m_flags & DEFER_RENDER) != 0;
        const int draw = (drawn & DEFER_RENDER) != 0;
        if (game || draw) {
            preburst_object_begin(child);
            preburst_distance_render(child, game, draw, render_deferred);
            preburst_object_end();
        }
        child->render_deferred_nodes();
    }
}
