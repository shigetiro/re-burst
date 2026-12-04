// sonar-override: psov3 .text:0x803DB15C seam
// A Ginja texture's size in bytes: the game's lines, the size the video seam's (seam/video.c), as GXGetTexBufferSize
// computes it.
#include "preburst_seam.h"

u32 get_texture_buffer_size(GinjaTextureHeader *header) {
    GXBool mipmap;
    if (header->flags & 0x80000000) {
        mipmap = 1;
    } else {
        mipmap = 0;
    }
    return preburst_texture_buffer_size(header->width, header->height, header->format, mipmap, 100);
}
