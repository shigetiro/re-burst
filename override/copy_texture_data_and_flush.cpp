// sonar-override: psov3 .text:0x803DA808 seam
// Texels copied into a texture's buffer: the game's lines, and the textures made from the buffer made again when
// next drawn (seam/texture.c).
#include "preburst_seam.h"

void copy_texture_data_and_flush(void *buf, const void *src, u32 size) {
    move_data(buf, src, size);
    preburst_draw_texels_changed(buf, size);
    DCFlushRange(buf, size);
}
