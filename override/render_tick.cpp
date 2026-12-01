// sonar-override: psov3 .text:0x801E3DA0 seam
// The game's render tick: the game's lines, its depth and viewport recorded for the draws (seam/screen.c) and the
// viewport kept in GX's state as well, which GXGetViewportv reads. The draw distance's frame begins first
// (seam/preburst_seam.h, The draw distance).
#include "preburst_seam.h"

void render_tick(void) {
    preburst_distance_frame();
    run_tasks();
    begin_effect_render();
    preburst_draw_depth(GX_TRUE, GX_ALWAYS, GX_FALSE);
    TCameraCtrl::restore_full_screen_view();
    set_cull_none();
    render_debug_text(debug_text_render_enabled);
    preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_TRUE);
    GXSetViewport(0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f);
    preburst_draw_viewport(0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f);
    set_cull_none();
    end_effect_render();
    copy_efb_to_framebuffer();
    present_frame();
    run_end_of_render_tasks();
}
