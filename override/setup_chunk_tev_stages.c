// sonar-override: psov3 .text:0x803E39EC seam
// A chunk strip's textured stages: under the render flag 0x80000 the chunk's extra stages and generators on top of its
// own, else one of each, and stage 0 the texture of map 0 by coordinates 0 times the vertex color (GX_MODULATE). GX's
// calls are handed to the draws' seam in their own values (preburst_draw_tev_counts, preburst_draw_tev_stage).
#include "preburst_seam.h"

void setup_chunk_tev_stages(void) {
    if ((u32) (model_render_flags & 0x80000) != 0) {
        preburst_draw_tev_counts(chunk_tev_stage_extra + 1, chunk_texgen_extra + 1);
    } else {
        preburst_draw_tev_counts(1, 1);
    }
    preburst_draw_tev_stage(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0, GX_MODULATE);
}
