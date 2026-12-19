// sonar-override: psov3 .text:0x8022A81C interpolation
// The game's shadow walk, each object's render_shadows() marked as its own and run through the draw distance's seam
// (seam/preburst_seam.h, The draw distance), as the draw walk marks render() (override/TObject_render_nodes.cpp).
// Everything else is the game's. Nothing in the decompilation retires it: the marks are the presenter's and the draw
// distance the port's, which the console has not.
#include "preburst_seam.h"

namespace {

void render_child_shadows(void *child) { static_cast<TObject *>(child)->render_shadows(); }

} // namespace

void TObject::render_shadows_for_each_node() {
#if defined(__DREAMCAST__)
    // PowerVR2 has no EFB framebuffer readback (has_framebuffer_copy == false), so FixedSink discards
    // SL_VIEW_SHADOW_MAP views; skip the shadow-pass object traversal and draw submission entirely.
    return;
#else
    const int32_t prev_subpass = preburst_view_subpass(1);
    for (TObject *child = this->m_down; child != NULL; child = child->m_next) {
        if (!(child->m_flags & DISALLOW_RENDER_SHADOWS)) {
            preburst_object_begin(child);
            preburst_distance_render(child, 1, 1, render_child_shadows);
            preburst_object_end();
            child->render_shadows_for_each_node();
        }
    }
    preburst_view_subpass(prev_subpass);
#endif
}
