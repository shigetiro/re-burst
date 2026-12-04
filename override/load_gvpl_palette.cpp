// sonar-override: psov3 .text:0x803DAFA8 portability
// A GVPL's tag and size are little-endian, which the game's swaps read (swap_u32_bytes.cpp). Its format and entry
// count, and the two fields beside them, are big-endian, which the console's CPU read as they lay: they are read here
// as the console read them. The entries stay the console's, as GX reads them. Everything else is the game's.
#include <sonar/endian.h>

s32 load_gvpl_palette(GvplChunk *chunk, GvplPalette *palette) {
    s32 word;
    reset_texture_error();
    word = chunk->magic;
    swap_u32_bytes((u32 *)&word);
    switch (word) {
    case FOURCC_LE('G', 'V', 'P', 'L'):
        word = chunk->size;
        swap_u32_bytes((u32 *)&word);
        move_data(palette->data, chunk->data, word - 8);
        palette->pad_06 = (s16)sl_load_be16(&chunk->pad_0A);
        palette->pad_08 = (s16)sl_load_be16(&chunk->pad_0C);
        palette->entry_count = (s16)sl_load_be16(&chunk->entry_count);
        palette->format = sl_load_be16(&chunk->format);
        break;
    default:
        return -1;
    }
    return 1;
}
