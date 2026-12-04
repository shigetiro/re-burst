// sonar-override: psov3 .text:0x801A5730 seam
// A font's palette loaded: the game's lines without GXDrawDone, which waits for GX's FIFO to drain; the port has no
// FIFO, and the palette's seam copies the entries as it is called (init_and_load_tlut.cpp).
#include "preburst_seam.h"

void TLanguage::load_palette_tlut(const char *filename, GvplPalette *palette, s32 tlut_name) {
    load_gvpl_palette_file(filename, palette);
    init_and_load_tlut(tlut_name, palette->format, palette->entry_count, palette->data);
}
