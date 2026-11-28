// sonar-override: psov3 .text:0x803DB20C seam
// A texture's texels freed: the textures made from them made again when next drawn (seam/texture.c), then the game's
// lines.
#include "osp_seam.h"

s32 free_texture_pixels(GinjaTextureHeader *header) {
    osp_draw_texels_changed(header->pixels, header->size);
    OSFreeToHeap(locked_cache_heap_handle, header->pixels);
    return 0;
}
