// sonar-override: psov3 .text:0x80327B40 seam
// A UvScrollBuffer's offset: the console sets each array it collected to the array's copy plus the offset's remainder
// of 256, in the models' bytes, which a draw then reads. Here the remainder is a value for the models' seam
// (preburst_models_buffer_offset), which sets each model the buffer collected to its values at the collect plus the
// remainder; the model's draws hand them to the Ninja kit, and nothing of the models is written or flushed. The
// remainder is the game's. Nothing retires it: it is the seam of a write into a model.
#include "preburst_seam.h"

void UvScrollBuffer::apply_uv_offset(s16 du, s16 dv) {
    s16 dx = du % 256;
    s16 dy = dv % 256;
    if (this->totals.count > 0) {
        preburst_models_buffer_offset(this, dx, dy);
    }
}
