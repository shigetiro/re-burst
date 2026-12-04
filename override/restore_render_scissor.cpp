// sonar-override: psov3 .text:0x8029E9F8 seam
// The sky's reflection's scissor put back to the whole frame: the game's lines, the scissor recorded for the draws
// (seam/screen.c). Nothing retires it: it is the reflection's seam.
#include "preburst_seam.h"

void restore_render_scissor(s32 reset_scissor) {
    if (scene_sora_reflect_active != 0) {
        pop_matrix();
        if (reset_scissor != 0) {
            preburst_draw_scissor(0, 0, 640, 480);
        }
    }
}
