// sonar-override: psov3 .text:0x803E2664 seam
// One texture coordinate, the vertex's own: GXSetNumTexGens(1)'s count goes to the draws' seam
// (preburst_draw_texgen_count). GXSetTexCoordGen2 of coordinates 0 from the vertex's GX_TG_TEX0 through the identity is
// how every screen and strip draw takes its vertices' coordinates (preburst_screen_vertex's uv), so it sets nothing the
// seam holds: the seam's generators are those past it (preburst_draw_texgen), which the receivers and refractions set.
#include "preburst_seam.h"

void setup_tex_gen(void) { preburst_draw_texgen_count(1); }
