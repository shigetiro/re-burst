// sonar-override: psov3 .text:0x803DAB9C seam
// A texture slot's texels loaded: the game's lines, and the texture made from them then, under the load, so that no
// draw decodes it (seam/texture.c). A load that fails makes nothing.
#include "preburst_seam.h"
#if defined(__DREAMCAST__)
#include <dolphin/os/OSAlloc.h>
#endif

s32 reload_texture_slot_pixels(s32 slot, const void *src) {
    GinjaSurfaceState *surface = texture_states[slot].surface;
    if (surface == 0) {
        texture_error.code = 1;
        return -1;
    }
#if defined(__DREAMCAST__)
    {
        const int is_ci = (surface->header.format == 8 || surface->header.format == 9 || surface->header.format == 10);
        if (!is_ci && surface->header.pixels != 0 && OSReferentSize(surface->header.pixels) < surface->header.size) {
            preburst_texture_loaded_direct(surface->header.pixels, src, surface->header.width, surface->header.height,
                                           (s32)surface->header.format, (surface->header.flags & 0x80000000) != 0);
            return 1;
        }
    }
#endif
    if (copy_texture_pixel_range(&surface->header, src, 0, surface->header.size) != 0) {
        texture_error.code = 8;
        return -1;
    }
    preburst_texture_loaded(surface->header.pixels, surface->header.width, surface->header.height,
                            (s32)surface->header.format, (surface->header.flags & 0x80000000) != 0);
    return 1;
}
