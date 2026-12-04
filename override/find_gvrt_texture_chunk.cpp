// sonar-override: psov3 .text:0x803D9C98 portability
// A GVR's chunk tags and sizes are little-endian, which the game's swaps read (swap_gvrt_word.cpp). Its global index
// and its texture's description are big-endian, which the console's CPU read as they lay, copying the description
// whole: they are read here as the console read them. Everything else is the game's.
#include <sonar/endian.h>

u32 *find_gvrt_texture_chunk(GvrTextureDesc *desc, u32 *out_id, u32 *data) {
    u32 tag;
    u32 *p = data;
    if (out_id != NULL) {
        *out_id = 0xFFFFFFFF;
    }
    do {
        tag = *p;
        swap_gvrt_word(&tag);
        switch (tag) {
        case FOURCC_LE('G', 'V', 'R', 'T'):
            desc->format = sl_load_be32(p + 2);
            desc->width = sl_load_be16((u8 *)(p + 2) + 4);
            desc->height = sl_load_be16((u8 *)(p + 2) + 6);
            return p + 4;
        case FOURCC_LE('G', 'B', 'I', 'X'): {
            u32 len;
            p++;
            len = *p++;
            swap_gvrt_word(&len);
            if (out_id != NULL) {
                *out_id = sl_load_be32(p);
            }
            p += len >> 2;
            break;
        }
        default:
            texture_error.code = 4;
            return NULL;
        }
    } while (tag != FOURCC_LE('G', 'V', 'R', 'T'));
    return p;
}
