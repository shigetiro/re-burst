// sonar-override: psov3 .text:0x803DAF68 portability
// Palette bank binding: identical to GinjaTextureHeader.c on desktop, and on Dreamcast uploads static CI4/CI8 textures
// whose palette is already loaded straight into PowerVR2 VRAM so their 32-64 KiB Main-RAM pixel buffers are reclaimed.
#if defined(__DREAMCAST__)
#include "preburst_seam.h"
#include <dolphin/os/OSAlloc.h>
#include <sonar/time.h>
extern OSHeapHandle sys_heap_handle;
#endif

void set_texture_palette_bank(GinjaTextureState *texture, s32 bank) {
    texture->tlut_name = bank;
#if defined(__DREAMCAST__)
    if (bank > 0 && bank != 75 && bank != 76 && texture->surface != 0) {
        GinjaTextureHeader *hdr = &texture->surface->header;
        const int is_ci = (hdr->format == 8 || hdr->format == 9 || hdr->format == 10);
        if (is_ci && hdr->pixels != 0 && hdr->size >= 1024u && OSReferentSize(hdr->pixels) >= hdr->size) {
            void *token = OSAllocFromHeap(sys_heap_handle, 32u);
            if (token != 0) {
                if (preburst_texture_loaded_ci_direct(token, hdr->pixels, hdr->width, hdr->height, (s32)hdr->format,
                                                      (hdr->flags & 0x80000000) != 0, bank)) {
                    static u32 dc_ci_uploads = 0;
                    void *old_pixels = hdr->pixels;
                    hdr->pixels = (u32 *)token;
                    OSFreeToHeap(sys_heap_handle, old_pixels);
                    if ((++dc_ci_uploads & 3u) == 0u)
                        sl_time_sleep_ns(18000000ull);
                } else {
                    OSFreeToHeap(sys_heap_handle, token);
                }
            }
        }
    }
#endif
}
