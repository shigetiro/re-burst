// sonar-override: psov3 .text:0x80349EB0 seam
// The quest load screen's top and bottom banner rules touch columns 0 and 640: marked PREBURST_KIND_EDGES so their
// outer ends reach a wider display's edges while the diagonal jogs and frame panels stay aligned at any UI scale.
#include "preburst_seam.h"

void TAdLoadQuestLineGC::render_by_state() {
    switch (m_state) {
    case 0:
        draw_frame_lines();
        return;
    case 1: {
        const int32_t kind_was = preburst_draw_kind(PREBURST_KIND_EDGES);
        draw_banner_lines();
        preburst_draw_kind(kind_was);
        return;
    }
    }
}
