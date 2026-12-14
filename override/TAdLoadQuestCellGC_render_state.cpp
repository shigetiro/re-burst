// sonar-override: psov3 .text:0x8034999C seam
// The quest's load, the game's lines, its scanlines and its letterbox bars, each the frame's width, anchored
// SL_ANCHOR_STRETCH (seam/screen.c, preburst_draw_anchor), so on a display wider than the console's frame they span
// it; its shaded panels, in state 2, stay the game's 2D in the middle.
#include "preburst_seam.h"

void TAdLoadQuestCellGC::render_state() {
    switch (this->m_state) {
    case SLOT_SCANLINES:
        preburst_draw_anchor(PREBURST_ANCHOR_STRETCH);
        draw_quest_load_scanlines();
        preburst_draw_anchor(0);
        return;
    case SLOT_LETTERBOX_BARS:
        preburst_draw_anchor(PREBURST_ANCHOR_STRETCH);
        draw_quest_load_letterbox_bars();
        preburst_draw_anchor(0);
        return;
    case SLOT_PANEL_OVERLAYS:
        draw_quest_load_panel_overlays();
        return;
    }
}
