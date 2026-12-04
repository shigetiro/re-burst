// sonar-override: psov3 .text:0x803DE084 portability
// A GVM's magic and size are little-endian, which the game's swaps read (bswap32_in_place.cpp). Its count and flags,
// and each texture chunk's description, are big-endian, which the console's CPU read as they lay: they are read here
// as the console read them, the description into a copy that bind_texlist_texture reads during the call. Everything
// else is the game's.
#include <sonar/endian.h>

s32 load_gvm_texture_archive(void *buf, NJS_TEXLIST *list) {
    s32 id;
    s32 tlut_name;
    s32 slot;
    GvrTextureChunk *chunk;
    GvrTextureDesc desc;
    s32 r;
    s32 i;
    s32 k;
    void *data;
    GvmTextureHeader *header;
    s32 n;
    tlut_name = -1;
    reset_texture_error();
    if (buf == NULL) {
        texture_error.code = 1;
        return -1;
    }
    gvm_stream_begin(buf);
    header = (GvmTextureHeader *)gvm_stream_read(sizeof(GvmTextureHeader));
    bswap32_in_place(&header->magic);
    bswap32_in_place(&header->size);
    if (header->magic != FOURCC_LE('G', 'V', 'M', 'H')) {
        texture_error.code = 4;
        return -1;
    }
    list->nbTexture = (s16)sl_load_be16(&header->texture_count);
    replace_gvm_texture_directory(list, calc_gvm_entry_stride(sl_load_be16(&header->flags)), header);
    gvm_stream_seek(header->size + 8, 0);
    seek_gvrt_chunk();
    n = list->nbTexture;
    for (i = 0; i < n; i++) {
        for (k = 0; k < n; k++) {
            if (i == (list->textures[k].attr & 0xFFFF)) {
                break;
            }
        }
        r = resolve_texlist_entry(list, k, &id, (u32 *)&tlut_name);
        if (r == -1) {
            texture_error.code = 7;
            return -1;
        }
        chunk = (GvrTextureChunk *)gvm_stream_read(sizeof(GvrTextureChunk));
        bswap32_in_place(&chunk->magic);
        bswap32_in_place(&chunk->size);
        if (chunk->magic != FOURCC_LE('G', 'V', 'R', 'T')) {
            texture_error.code = 4;
            return -1;
        }
        data = gvm_stream_read(chunk->size - 8);
        if (r == 0) {
            desc.format = sl_load_be32(&chunk->desc.format);
            desc.width = sl_load_be16(&chunk->desc.width);
            desc.height = sl_load_be16(&chunk->desc.height);
            switch (bind_texlist_texture(list, k, id, tlut_name, &desc, &slot)) {
            case -1:
                texture_error.code = 6;
                return -1;
            case 0:
                if (reload_texture_slot_pixels(slot, data) == -1) {
                    release_texture_slot(slot);
                    return -1;
                }
                do {
                } while (is_gvm_load_ok() != 1);
                break;
            }
        }
    }
    return 1;
}
