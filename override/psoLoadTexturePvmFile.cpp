// sonar-override: psov3 .text:0x801E468C portability
// GVM texture archive loader: identical to psoLoadTexture.cpp on desktop, and streams archives larger than the 256 KiB
// tmp_buf through TGStream one GVRT texture at a time on Dreamcast instead of allocating a 1-1.5 MiB contiguous buffer.
#if defined(__DREAMCAST__)
#include "preburst_seam.h"

static int32_t preburst_gstream_read_cb(void *ctx, void *dst, uint32_t len) {
    TGStream *stream = (TGStream *)ctx;
    return stream->read_data(dst, (s32)len);
}
#endif

s32 psoLoadTexturePvmFile(const char *name, NJS_TEXLIST *texlist) {
    char path[64];
    u8 *buf;
    s32 allocated;
    s32 size;
    s32 ret;
    pump_frames();
    strncpy(path, name, sizeof(path));
    if (compare_file_extension(path, "gvm") != 0) {
        change_file_extension(0, path, "gvm");
    }
    size = TGStream::get_resource_file_size(path);
    if (size <= 0) {
        file_debug_printf("psoLoadTexturePvmFile:%s file not found.", name);
        return -1;
    }
#if defined(__DREAMCAST__)
    if (size > 0x40000) {
        TGStream stream(path, 0);
        ret = preburst_load_gvm_stream(preburst_gstream_read_cb, &stream, texlist);
        if (ret < 0) {
            file_debug_printf("psoLoadTexturePvmFile:%s load error.", name);
        }
        return ret;
    }
#endif
    allocated = 0;
    size = ((size + 0x7FF) / 0x800) * 0x800;
    if (size > 0x40000) {
        buf = static_cast<u8 *>(alloc(size));
        if (buf == 0) {
            return -1;
        }
        allocated = 1;
    } else {
        buf = (u8 *)tmp_buf_use_req("LoadTexturePvm");
    }
    TGStream::gsSctLoadFile(path, buf);
    ret = load_gvm_texture_archive(buf, texlist);
    if (allocated != 0) {
        safe_free(buf);
    } else {
        tmp_buf_release("LoadTexturePvm");
    }
    if (ret < 0) {
        file_debug_printf("psoLoadTexturePvmFile:%s load error.", name);
    }
    return ret;
}
