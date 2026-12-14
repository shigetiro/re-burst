// sonar-override: psov3 .text:0x8023E4B4 portability
// Streamed PRS texture loader: identical to PrsTextureLoad.cpp on desktop, and streams GVM textures one GVRT chunk at
// a time through an 8 KiB PRS ring window on Dreamcast instead of reserving a 1 MiB whole-archive buffer.
#if defined(__DREAMCAST__)
#include "preburst_seam.h"
#endif

s32 load_streamed_prs_texture(const char *name, NJS_TEXLIST *texlist) {
    void *h;
    void *buf;
    sprintf(texture_prs_stream_filename_buffer, "%s.prs", name);
    h = load_disc_file(texture_prs_stream_filename_buffer);
    if (h == NULL) {
        safe_free(h);
        return 0;
    }
#if defined(__DREAMCAST__)
    (void)buf;
    preburst_load_prs_gvm_stream((const uint8_t *)h, texlist);
    safe_free(h);
    return 1;
#else
    buf = alloc(STREAMED_PRS_TEXTURE_BUFFER_SIZE);
    prs_decompress_buffer(h, buf);
    load_gvm_texture_archive(buf, texlist);
    safe_free(buf);
    safe_free(h);
    return 1;
#endif
}
