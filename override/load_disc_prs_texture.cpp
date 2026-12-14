// sonar-override: psov3 .text:0x8023E554 portability
// Disc PRS texture loader: identical to PrsTextureLoad.cpp on desktop, and streams GVM textures one GVRT chunk at a
// time through an 8 KiB PRS ring window on Dreamcast instead of reserving a 2 MiB whole-archive buffer.
#if defined(__DREAMCAST__)
#include "preburst_seam.h"
#endif

s32 load_disc_prs_texture(const char *name, NJS_TEXLIST *texlist) {
    AdxfHandle *file;
    s32 sectors;
    void *c;
    void *b;
    sprintf(texture_prs_disc_filename_buffer, "%s.prs", name);
    if (get_resource_file_size(texture_prs_disc_filename_buffer) != -1) {
        file = ADXF_Open(texture_prs_disc_filename_buffer, 0);
        sectors = ADXF_GetFsizeSct(file);
        ADXF_Close(file);
#if defined(__DREAMCAST__)
        (void)c;
        b = xmalloc(sectors << 11);
        if (b != NULL && read_disc_file(texture_prs_disc_filename_buffer, b) != -1) {
            preburst_load_prs_gvm_stream((const uint8_t *)b, texlist);
        }
        if (b != NULL) {
            xfree(b);
        }
        return 1;
#else
        b = xmalloc(sectors << 11);
        if (read_disc_file(texture_prs_disc_filename_buffer, b) != -1) {
            c = xmalloc(DISC_PRS_TEXTURE_BUFFER_SIZE);
            prs_decompress_buffer(b, c);
            load_gvm_texture_archive(c, texlist);
            xfree(c);
        }
        xfree(b);
        return 1;
#endif
    }
    return 0;
}
