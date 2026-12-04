// sonar-override: psov3 .text:0x80033684 seam
// The game stores the shell's material colours, their halves swapped as the chunk wants them, in the chunks' polygon
// lists, which no draw on the kit reads. Each store is the models' seam's (preburst_models_store32, seam/models.cpp):
// the console's word at the console's offset, its bytes kept as values that the models' draws take
// (sl_ninja_list_write); no model byte is written. SWAP_COLOR_HALVES is the unit's, defined again here for the
// splice. Everything else is the game's. Nothing retires it: it is the seam of a write into a model.
#include "preburst_seam.h"

#ifndef SWAP_COLOR_HALVES
#define SWAP_COLOR_HALVES(x) ((((x) & 0xFF00) << 16) | ((x) >> 16) | (((x) & 0xFF) << 16))
#endif

void TBoss2DeRolLe::update_pulsing_colors() {
    s32 i;
    f32 t;
    u8 v;
    u32 c;
    f32 ph;
    t = pulse_phase;
    if (t > 1.0f) {
        t = 2.0f - t;
    }
    v = __cvt_fp2unsigned(255.0f * __fmadds(0.9f, t, 0.1f));
    c = 0xFF000000;
    c |= v << 16;
    c |= v >> 2;
    preburst_models_store32(boss2_derolle_primary_color_targets[0], SWAP_COLOR_HALVES(c));
    preburst_models_store32(boss2_derolle_primary_color_targets[2], SWAP_COLOR_HALVES(c));
    c = 0xFF000000;
    c |= v << 16;
    c |= v << 8;
    preburst_models_store32(boss2_derolle_primary_color_targets[1], SWAP_COLOR_HALVES(c));
    ph = pulse_phase;
    for (i = 0; i < 10; i++) {
        ph += 0.2f;
        if (ph > 2.0f) {
            ph -= 2.0f;
        }
        t = ph;
        if (ph > 1.0f) {
            t = 2.0f - ph;
        }
        v = __cvt_fp2unsigned(255.0f * __fmadds(0.9f, t, 0.1f));
        c = 0xFF000000;
        c |= v << 16;
        c |= v << 8;
        preburst_models_store32(&boss2_derolle_segment_color_targets[i]->diffuse, SWAP_COLOR_HALVES(c));
    }
}
