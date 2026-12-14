// sonar-override: psov3 .text:0x801A5694 seam
// Each palette entry read and written in the console's byte order, in which the palette stays for GX
// (load_gvpl_palette.cpp), where the game's reads and writes of each as a value take the host's, and the last line,
// GXDrawDone, which waits for GX's FIFO to drain, gone: the port has no FIFO, and the palette's seam copies the entries
// as it is called (init_and_load_tlut.cpp). Everything else is the game's.
#include <sonar/endian.h>

void TLanguage::decode_font_data(const char *filename, GvplPalette *palette, s32 tlut_name, s32 inverted_tlut_name) {
    s32 i;
    u16 *entry;
    u16 color;

    load_palette_tlut(filename, palette, tlut_name);
    entry = (u16 *)palette->data;
    for (i = palette->entry_count; i > 0; i--) {
        color = sl_load_be16(entry);
        if (color & 0x8000) {
            sl_store_be16(entry, color ^ 0x7FFF);
        } else {
            sl_store_be16(entry, (u16)((color ^ 0xFFF) | 0x7000));
        }
        entry += 1;
    }
    // The entries sit in the temporary buffer (TLanguage::load_fonts), which is stored whole.
    DCStoreRange(palette->data, TMP_BUF_SIZE);
    init_and_load_tlut(inverted_tlut_name, palette->format, palette->entry_count, palette->data);
}
