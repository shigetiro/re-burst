// sonar-override: psov3 .text:0x803DB20C seam
// A texture's texels freed: the textures made from them made again when next drawn (seam/texture.c), then the game's
// lines. On Dreamcast, texture buffers share sys_heap_handle (matching override/alloc_buffer_from_heap.cpp).
#include "preburst_seam.h"

#if defined(__DREAMCAST__)
extern OSHeapHandle sys_heap_handle;
#endif

s32 free_texture_pixels(GinjaTextureHeader *header) {
    preburst_draw_texels_changed(header->pixels, header->size);
#if defined(__DREAMCAST__)
    OSFreeToHeap(sys_heap_handle, header->pixels);
#else
    OSFreeToHeap(locked_cache_heap_handle, header->pixels);
#endif
    return 0;
}
