// sonar-override: psov3 .text:0x802A8A94 seam
// An indirect lookup's texture written anew: the game copies the control's 4 KiB of texels from source, which the
// texture's host copy must take again, as preburst_draw_texels_changed tells it; the callers deform them further in
// the same task, before any draw reads them. Nothing retires it: it is the indirect texture's seam.
#include "preburst_seam.h"

void TEffIndirectCtrl::copy_and_flush_texture(u8 *source) {
    memcpy(pixels, source, 0x1000);
    DCFlushRange(pixels, 0x1000);
    preburst_draw_texels_changed(pixels, 0x1000);
}
