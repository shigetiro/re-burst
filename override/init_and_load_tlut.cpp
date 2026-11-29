// sonar-override: psov3 .text:0x803DB05C seam
// A palette loaded to a name: its entries copied for the textures that read the name (seam/texture.c).
#include "preburst_seam.h"

void init_and_load_tlut(s32 tlut_name, s32 format, s32 entry_count, void *entries) {
    preburst_draw_tlut(tlut_name, format, entry_count, entries);
}
