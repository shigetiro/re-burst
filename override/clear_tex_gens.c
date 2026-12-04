// sonar-override: psov3 .text:0x803E2640 seam
// No texture coordinates are made: GXSetNumTexGens(0)'s count goes to the draws' seam (preburst_draw_texgen_count).
#include "preburst_seam.h"

void clear_tex_gens(void) { preburst_draw_texgen_count(0); }
