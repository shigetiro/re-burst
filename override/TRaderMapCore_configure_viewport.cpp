// sonar-override: psov3 .text:0x801F9178 seam
// The radar's view: the game's lines, its viewport and scissor box offsets recorded for the draws (seam/screen.c), so
// the radar's map and markers land in the radar's box, which set_view_scissor's scissor less this offset places, and
// GX's viewport kept beside them for GXGetViewportv. Nothing retires it: it is the draws' seam.
#include "preburst_seam.h"

void TRaderMapCore::configure_viewport(const RadarViewportParameters* view) {
    f32 offset_x;
    f32 offset_y;
    GXSetViewport(0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f);
    preburst_draw_viewport(0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f);
    preburst_draw_scissor_offset(0, 0);
    offset_x = -(view->center_x - 320.0f);
    offset_y = -(view->center_y - 240.0f);
    set_screen_center(view->center_x, view->center_y);
    preburst_draw_scissor_offset((s32)offset_x, (s32)offset_y);
}
