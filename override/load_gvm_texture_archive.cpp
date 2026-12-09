// sonar-override: psov3 .text:0x803DE084 portability
// A GVM's magic and size are little-endian, which the game's swaps read (bswap32_in_place.cpp). Its count and flags,
// and each texture chunk's description, are big-endian, which the console's CPU read as they lay: they are read here
// as the console read them, the description into a copy that bind_texlist_texture reads during the call. Everything
// else is the game's.
#include <sonar/endian.h>
#if defined(__DREAMCAST__)
#include <sonar/time.h>
#include <stdlib.h>
#include <string.h>
#endif
#include "preburst_seam.h"

#if defined(__DREAMCAST__)
static int preburst_gvm_skip(int32_t (*read_fn)(void *, void *, uint32_t), void *ctx, uint32_t len) {
    u8 scratch[512];
    while (len > 0u) {
        const uint32_t step = len > sizeof(scratch) ? (uint32_t)sizeof(scratch) : len;
        if (read_fn(ctx, scratch, step) != (int32_t)step)
            return 0;
        len -= step;
    }
    return 1;
}

int32_t preburst_load_gvm_stream(int32_t (*read_fn)(void *ctx, void *dst, uint32_t len), void *ctx, void *texlist_ptr) {
    NJS_TEXLIST *list = (NJS_TEXLIST *)texlist_ptr;
    u32 head8[2];
    u32 gvmh_magic;
    u32 gvmh_size;
    u8 *gvmh_buf;
    GvmTextureHeader *header;
    u32 tag_raw;
    u32 tag_magic;
    s32 id;
    s32 tlut_name = -1;
    s32 slot;
    s32 r;
    s32 i;
    s32 k;
    s32 n;
    u8 *chunk_buf = NULL;
    u32 chunk_cap = 0;

    reset_texture_error();
    if (read_fn == NULL || list == NULL) {
        texture_error.code = 1;
        return -1;
    }
    if (read_fn(ctx, head8, 8u) != 8) {
        texture_error.code = 4;
        return -1;
    }
    gvmh_magic = sl_load_le32(&head8[0]);
    gvmh_size = sl_load_le32(&head8[1]);
    if (gvmh_magic != FOURCC_LE('G', 'V', 'M', 'H') || gvmh_size < sizeof(GvmTextureHeader) - 8u ||
        gvmh_size > (256u << 10)) {
        texture_error.code = 4;
        return -1;
    }
    gvmh_buf = (u8 *)malloc(gvmh_size + 8u);
    if (gvmh_buf == NULL) {
        texture_error.code = 6;
        return -1;
    }
    memcpy(gvmh_buf, head8, 8u);
    if (read_fn(ctx, gvmh_buf + 8u, gvmh_size) != (int32_t)gvmh_size) {
        free(gvmh_buf);
        texture_error.code = 4;
        return -1;
    }
    gvm_stream_begin(gvmh_buf);
    header = (GvmTextureHeader *)gvm_stream_read(sizeof(GvmTextureHeader));
    list->nbTexture = (s16)sl_load_be16(&header->texture_count);
    replace_gvm_texture_directory(list, calc_gvm_entry_stride(sl_load_be16(&header->flags)), header);
    free(gvmh_buf);

    n = list->nbTexture;
    if (n <= 0)
        return 1;

    for (;;) {
        if (read_fn(ctx, &tag_raw, 4u) != 4) {
            texture_error.code = 4;
            return -1;
        }
        tag_magic = sl_load_le32(&tag_raw);
        if (tag_magic == FOURCC_LE('G', 'V', 'R', 'T'))
            break;
        {
            u32 skip_raw = 0;
            if (read_fn(ctx, &skip_raw, 4u) != 4) {
                texture_error.code = 4;
                return -1;
            }
            if (!preburst_gvm_skip(read_fn, ctx, sl_load_le32(&skip_raw))) {
                texture_error.code = 4;
                return -1;
            }
        }
    }

    for (i = 0; i < n; i++) {
        GvrTextureChunk chunk;
        u32 data_len;
        for (k = 0; k < n; k++) {
            if (i == (list->textures[k].attr & 0xFFFF))
                break;
        }
        r = resolve_texlist_entry(list, k, &id, (u32 *)&tlut_name);
        if (r == -1) {
            free(chunk_buf);
            texture_error.code = 7;
            return -1;
        }
        if (i == 0) {
            chunk.magic = tag_raw;
            if (read_fn(ctx, ((u8 *)&chunk) + 4u, (uint32_t)(sizeof(GvrTextureChunk) - 4u)) !=
                (int32_t)(sizeof(GvrTextureChunk) - 4u)) {
                free(chunk_buf);
                texture_error.code = 4;
                return -1;
            }
        } else {
            if (read_fn(ctx, &chunk, (uint32_t)sizeof(GvrTextureChunk)) != (int32_t)sizeof(GvrTextureChunk)) {
                free(chunk_buf);
                texture_error.code = 4;
                return -1;
            }
        }
        bswap32_in_place(&chunk.magic);
        bswap32_in_place(&chunk.size);
        if (chunk.magic != FOURCC_LE('G', 'V', 'R', 'T') || chunk.size < 8u) {
            free(chunk_buf);
            texture_error.code = 4;
            return -1;
        }
        data_len = chunk.size - 8u;
        if (r == 0) {
            GvrTextureDesc desc;
            s32 bind_r;
            if (data_len > chunk_cap) {
                u8 *nb = (u8 *)realloc(chunk_buf, data_len);
                if (nb == NULL) {
                    free(chunk_buf);
                    texture_error.code = 6;
                    return -1;
                }
                chunk_buf = nb;
                chunk_cap = data_len;
            }
            if (data_len > 0u && read_fn(ctx, chunk_buf, data_len) != (int32_t)data_len) {
                free(chunk_buf);
                texture_error.code = 4;
                return -1;
            }
            desc.format = sl_load_be32(&chunk.desc.format);
            desc.width = sl_load_be16(&chunk.desc.width);
            desc.height = sl_load_be16(&chunk.desc.height);
            preburst_texture_direct_upload(1);
            bind_r = bind_texlist_texture(list, k, id, tlut_name, &desc, &slot);
            preburst_texture_direct_upload(0);
            switch (bind_r) {
            case -1:
                free(chunk_buf);
                texture_error.code = 6;
                return -1;
            case 0:
                if (reload_texture_slot_pixels(slot, chunk_buf) == -1) {
                    release_texture_slot(slot);
                    free(chunk_buf);
                    return -1;
                }
                do {
                } while (is_gvm_load_ok() != 1);
                if ((i & 3) == 3)
                    sl_time_sleep_ns(18000000ull);
                break;
            }
        } else if (data_len > 0u) {
            if (!preburst_gvm_skip(read_fn, ctx, data_len)) {
                free(chunk_buf);
                texture_error.code = 4;
                return -1;
            }
        }
    }
    free(chunk_buf);
    return 1;
}

typedef struct PreburstPrsStream {
    const u8 *src;
    u8 *win;
    u32 control_bits;
    s32 bits_left;
    u32 win_pos;
    u32 copy_rem;
    s32 copy_off;
    int eof;
} PreburstPrsStream;

static u32 preburst_prs_bit(PreburstPrsStream *s) {
    u32 b;
    if (--s->bits_left == 0) {
        s->control_bits = *s->src++;
        s->bits_left = 8;
    }
    b = s->control_bits & 1u;
    s->control_bits >>= 1;
    return b;
}

static int32_t preburst_prs_read(void *ctx, void *dst, uint32_t len) {
    PreburstPrsStream *s = (PreburstPrsStream *)ctx;
    u8 *out = (u8 *)dst;
    uint32_t done = 0;
    while (done < len) {
        if (s->copy_rem > 0u) {
            const u8 b = s->win[(s->win_pos + (u32)s->copy_off) & 0x1FFFu];
            s->win[s->win_pos & 0x1FFFu] = b;
            s->win_pos++;
            out[done++] = b;
            s->copy_rem--;
            continue;
        }
        if (s->eof)
            break;
        if (preburst_prs_bit(s)) {
            const u8 b = *s->src++;
            s->win[s->win_pos & 0x1FFFu] = b;
            s->win_pos++;
            out[done++] = b;
        } else if (preburst_prs_bit(s)) {
            u32 size = *s->src++;
            u32 hi = *s->src++;
            if ((hi | size) == 0u) {
                s->eof = 1;
                break;
            }
            s->copy_off = (s32)(hi << 5) + (s32)(size >> 3) - 0x2000;
            size &= 7u;
            if (size != 0u) {
                size += 2u;
            } else {
                size = (u32)(*s->src++) + 1u;
            }
            s->copy_rem = size;
        } else {
            const u32 a = preburst_prs_bit(s);
            const u32 b = preburst_prs_bit(s);
            s->copy_rem = (a << 1) + b + 2u;
            s->copy_off = (s32)(*s->src++) - 256;
        }
    }
    return (int32_t)done;
}

int32_t preburst_load_prs_gvm_stream(const uint8_t *prs_src, void *texlist_ptr) {
    PreburstPrsStream st;
    int32_t ret;
    if (prs_src == NULL || texlist_ptr == NULL)
        return -1;
    st.win = (u8 *)malloc(0x2000u);
    if (st.win == NULL)
        return -1;
    memset(st.win, 0, 0x2000u);
    st.src = prs_src;
    st.control_bits = 0;
    st.bits_left = 1;
    st.win_pos = 0;
    st.copy_rem = 0;
    st.copy_off = 0;
    st.eof = 0;
    ret = preburst_load_gvm_stream(preburst_prs_read, &st, texlist_ptr);
    free(st.win);
    return ret;
}
#endif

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
#if defined(__DREAMCAST__)
            preburst_texture_direct_upload(1);
#endif
            const s32 bind_r = bind_texlist_texture(list, k, id, tlut_name, &desc, &slot);
#if defined(__DREAMCAST__)
            preburst_texture_direct_upload(0);
#endif
            switch (bind_r) {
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
#if defined(__DREAMCAST__)
                if ((i & 3) == 3)
                    sl_time_sleep_ns(18000000ull);
#endif
                break;
            }
        }
    }
    return 1;
}
