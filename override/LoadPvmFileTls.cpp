// sonar-override: psov3 .text:0x801E4874 portability
// GVM texture list loader: identical to psoLoadTexture.cpp on desktop, and streams archives larger than 256 KiB via
// TGStream + preburst_load_gvm_stream on Dreamcast so archives such as tecregular.gvm / technic.gvm never allocate a
// contiguous 256-600 KiB staging buffer in Main RAM.
#if defined(__DREAMCAST__)
#include "FourCC.h"
#include "preburst_seam.h"
#include <sonar/endian.h>
#include <stdlib.h>
#include <string.h>

static int32_t preburst_tls_gstream_read_cb(void *ctx, void *dst, uint32_t len) {
    TGStream *stream = (TGStream *)ctx;
    return stream->read_data(dst, (s32)len);
}
#endif

NJS_TEXLIST *LoadPvmFileTls(const char *name) {
    s32 count;
    s32 i;
    NJS_TEXLIST *res;
    NJS_TEXNAME *ent;
    char *str;
    u8 *buf;
    u8 *big;
    s32 size;
    GvmFileHeader hdr;
    big = NULL;
    pump_frames();
    size = TGStream::get_resource_file_size(name);
    if (size <= 0) {
        file_debug_printf("LoadPvmFileTls:%s load error.", name);
        return NULL;
    }
#if defined(__DREAMCAST__)
    if (size > 0x40000) {
        u32 head8[2];
        u32 gvmh_size;
        u8 *gvmh_buf;
        {
            TGStream hdr_stream(name, 0);
            if (hdr_stream.read_data(head8, 8) != 8) {
                return NULL;
            }
            if (sl_load_le32(&head8[0]) != FOURCC_LE('G', 'V', 'M', 'H')) {
                return NULL;
            }
            gvmh_size = sl_load_le32(&head8[1]);
            if (gvmh_size < sizeof(GvmFileHeader) - 8u || gvmh_size > (256u << 10)) {
                return NULL;
            }
            gvmh_buf = (u8 *)malloc(gvmh_size + 8u);
            if (gvmh_buf == NULL) {
                return NULL;
            }
            memcpy(gvmh_buf, head8, 8u);
            if (hdr_stream.read_data(gvmh_buf + 8u, (s32)gvmh_size) != (s32)gvmh_size) {
                free(gvmh_buf);
                return NULL;
            }
        }
        count = TLanguage::read_file_header(gvmh_buf, &hdr);
        if (count == 0) {
            free(gvmh_buf);
            return NULL;
        }
        res = (NJS_TEXLIST *)alloc_zeroed_array(1, sizeof(NJS_TEXLIST) + count * (sizeof(NJS_TEXNAME) + 32));
        if (res == NULL) {
            free(gvmh_buf);
            return NULL;
        }
        res->nbTexture = count;
        i = 0;
        res->textures = (NJS_TEXNAME *)(res + 1);
        ent = (NJS_TEXNAME *)(res + 1);
        str = (char *)(ent + count);
        for (; i < count; i++, ent++, str += 32) {
            ent->filename = str;
            language_read_cursor += 2;
            if (hdr.flags & 1) {
                TLanguage::read_into_buffer(str, 28);
                str[28] = 0;
            }
            if (hdr.flags & 2) {
                language_read_cursor += 2;
            }
            if (hdr.flags & 4) {
                language_read_cursor += 2;
            }
            if (hdr.flags & 8) {
                language_read_cursor += 4;
            }
        }
        free(gvmh_buf);
        {
            TGStream stream(name, 0);
            preburst_load_gvm_stream(preburst_tls_gstream_read_cb, &stream, res);
        }
        return res;
    }
#endif
    size = ((size + 0x7FF) / 0x800) * 0x800;
    if (size > 0x40000) {
        big = static_cast<u8 *>(alloc(size));
        buf = big;
    } else {
        buf = tmp_buf_use_req("LoadPvmFileTls");
    }
    TGStream::gsSctLoadFile(name, buf);
    count = TLanguage::read_file_header(buf, &hdr);
    if (count == 0) {
        if (big != NULL) {
            safe_free(big);
        } else {
            tmp_buf_release("LoadPvmFileTls");
        }
        return NULL;
    }
    res = (NJS_TEXLIST *)alloc_zeroed_array(1, sizeof(NJS_TEXLIST) + count * (sizeof(NJS_TEXNAME) + 32));
    res->nbTexture = count;
    i = 0;
    res->textures = (NJS_TEXNAME *)(res + 1);
    ent = (NJS_TEXNAME *)(res + 1);
    str = (char *)(ent + count);
    for (; i < count; i++, ent++, str += 32) {
        ent->filename = str;
        language_read_cursor += 2;
        if (hdr.flags & 1) {
            TLanguage::read_into_buffer(str, 28);
            str[28] = 0;
        }
        if (hdr.flags & 2) {
            language_read_cursor += 2;
        }
        if (hdr.flags & 4) {
            language_read_cursor += 2;
        }
        if (hdr.flags & 8) {
            language_read_cursor += 4;
        }
    }
    load_gvm_texture_archive(buf, res);
    if (big != NULL) {
        safe_free(big);
    } else {
        tmp_buf_release("LoadPvmFileTls");
    }
    return res;
}
