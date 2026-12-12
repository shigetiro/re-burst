// sonar-override: psov3 .text:0x803DB20C seam
// A texture's texels freed: the textures made from them made again when next drawn (seam/texture.c), then the game's
// lines. On Dreamcast, texture buffers share sys_heap_handle (matching override/alloc_buffer_from_heap.cpp).
#include "preburst_seam.h"

#if defined(__DREAMCAST__)
#include <dolphin/os/OSAlloc.h>
extern OSHeapHandle sys_heap_handle;
#endif

s32 free_texture_pixels(GinjaTextureHeader *header) {
#if defined(__DREAMCAST__)
    // Direct-uploaded textures and GPU-only render targets hold a 32-byte token from sys_heap_handle while
    // header->size still records the full GX texture byte count; clamp the invalidation span to the actual
    // allocation so freeing one token never evicts neighboring live textures.
    const u32 ref_size = header->pixels != 0 ? OSReferentSize(header->pixels) : 0u;
    const u32 span = (ref_size != 0u && ref_size < header->size) ? ref_size : header->size;
    preburst_draw_texels_changed(header->pixels, span);
    OSFreeToHeap(sys_heap_handle, header->pixels);
#else
    preburst_draw_texels_changed(header->pixels, header->size);
    OSFreeToHeap(locked_cache_heap_handle, header->pixels);
#endif
    return 0;
}
