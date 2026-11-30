// sonar-override: psov3 .text:0x80019BD8 seam
// The menus' rules, the game's lines, their draws marked as the game's 2D whose content reaches the frame's edges
// (seam/screen.c, preburst_draw_kind): each rule is a strip from a join to the frame's left or right edge, untextured,
// so on a display wider than the console's frame its outer end reaches the display's edge and its join stays on the
// text it frames. A rule that grows in from the edge covers the added columns from its first frame.
#include "preburst_seam.h"

void TAdDrawLineCtrl::render() {
    if (render_mode == 0) {
        if (defer_render() != 0) {
            return;
        }
        set_depth_buffer_settings_2();
    } else if (get_main_phase() == MAIN_PHASE_TITLE && TMainTask::get_render_pass() == 1) {
        return;
    }
    set_default_alpha_blend();
    if (child_root != NULL) {
        preburst_draw_kind(PREBURST_KIND_EDGES);
        child_root->render_nodes();
        preburst_draw_kind(0);
    }
    if (render_mode == 0) {
        restore_saved_depth_alpha_state();
    }
}
