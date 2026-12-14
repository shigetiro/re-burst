// sonar-override: psov3 .text:0x800FAE1C seam
// A fog entry's fog and range adjustment: the game's lines, the range adjustment's table made and set by the fog's
// seam (seam/lights.c), as GXInitFogAdjTable makes it and GXSetFogRangeAdj writes it.
#include "preburst_seam.h"

void TFogCtrl::apply_fog_entry() {
    GXFogAdjTable tbl;
    set_scene_fog_type(2);
    set_scene_fog_color((color << 8) | (color >> 24));
    set_scene_fog_distances(start, end);
    if (!is_split_screen()) {
        if (width >= fog_range_adjust_max_width) {
            width = fog_range_adjust_max_width;
        } else if (width <= FOG_ZERO) {
            width = FOG_ZERO;
        }
        preburst_fog_range_table(tbl.r, width, scene_projection_state.matrix);
        preburst_fog_range(GX_TRUE, 0x140, tbl.r);
    } else {
        if (width >= 320.0f) {
            width = 320.0f;
        } else if (width <= FOG_ZERO) {
            width = FOG_ZERO;
        }
        preburst_fog_range_table(tbl.r, width, scene_projection_state.matrix);
        preburst_fog_range(GX_TRUE, 0xA0, tbl.r);
    }
    end_effect_render();
}
