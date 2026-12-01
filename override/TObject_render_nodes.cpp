// sonar-override: psov3 .text:0x8022A87C interpolation
// The game's draw walk, each object's render() marked as its own (seam/objects.cpp, preburst_object_begin): every draw
// it makes on the kits takes the object's identity, so the presenter blends it with that object's draw of the last
// tick whatever else the frame drew before it. Its children are their own objects, walked after its end. Each render
// is drawn through the draw distance's seam (seam/preburst_seam.h, The draw distance): with sonar.video.draw_distance
// at its default the seam calls it as the game does, and on it draws a pool object whose tests of a distance answer
// the drawing otherwise than the game twice, for the drawing and then, its bytes put back and its draws muted, for the
// game, so the game keeps what its own render writes. Everything else is the game's. Its kind is the identity's, which
// it serves at every setting; the draw distance's part is an enhancement whose default is the game's draw. Nothing in
// the decompilation retires it: the marks are the presenter's and the draw distance the port's, which the console has
// not.
#include "preburst_seam.h"

namespace {

void render_child(void *child) { static_cast<TObject *>(child)->render(); }

} // namespace

void TObject::render_nodes() {
    for (TObject *child = this->m_down; child != NULL; child = child->m_next) {
        if (!(child->m_flags & DISALLOW_RENDER)) {
            preburst_object_begin(child);
            preburst_distance_render(child, 1, 1, render_child);
            preburst_object_end();
            child->render_nodes();
        }
    }
}
