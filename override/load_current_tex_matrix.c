// sonar-override: psov3 .text:0x803E1D54 seam
// The current matrix loaded as a texture matrix, as the game loads it: to the draws' seam's store of texture matrices
// (preburst_draw_texture_matrix), which the texture coordinates of the seams' draws read by slot.
#include "preburst_seam.h"

void load_current_tex_matrix(s32 index) {
    preburst_draw_texture_matrix(tex_matrix_id_table[index], *current_matrix, GX_MTX3x4);
}
