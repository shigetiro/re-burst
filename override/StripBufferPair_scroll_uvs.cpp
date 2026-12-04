// sonar-override: psov3 .text:0x800F5BC0 seam
// A StripBufferPair's scroll: the console sets each strip it collected to the strip's copy plus the scroll's remainder
// of 256, in the models' polygon lists, which a draw then reads. Here the remainder is a value for the models' seam
// (preburst_models_strips_offset), which sets each model the pair collected to its values at the collect plus the
// remainder; the model's draws hand them to the Ninja kit, and nothing of the models is written. The remainder is the
// game's. Nothing retires it: it is the seam of a write into a model.
#include "preburst_seam.h"

void StripBufferPair::scroll_uvs(s16 scroll_u, s16 scroll_v) {
    scroll_u %= 256;
    scroll_v %= 256;
    if (strip_count > 0) {
        preburst_models_strips_offset(this, scroll_u, scroll_v);
    }
}
