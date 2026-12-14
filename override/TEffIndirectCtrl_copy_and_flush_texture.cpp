// sonar-override: psov3 .text:0x802A8A94 seam
// An indirect lookup's texture written anew: the game copies the control's 4 KiB of texels from source, which the
// texture's host copy must take again, as preburst_draw_texels_changed tells it; the callers deform them further in
// the same task, before any draw reads them. Nothing retires it: it is the indirect texture's seam.
#include "preburst_seam.h"

void TEffIndirectCtrl::copy_and_flush_texture(u8 *source) {
    memcpy(pixels, source, sizeof(source_buffers[0]->pixels));
    DCFlushRange(pixels, sizeof(source_buffers[0]->pixels));
    preburst_draw_texels_dynamic(pixels, sizeof(source_buffers[0]->pixels));
}
