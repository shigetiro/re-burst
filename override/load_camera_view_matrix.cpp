// sonar-override: psov3 .text:0x803E2190 seam
// The camera's matrix as the position matrix of the 3D the game writes with GXBegin, its particle strips, trails, lines
// and fans (seam/strip.cpp): the game's line, the matrix recorded for the draws (seam/screen.c) as GX loads it. Nothing
// retires it: it is the draws' seam.
#include "preburst_seam.h"

void load_camera_view_matrix(void) {
    preburst_draw_position_matrix(*current_matrix);
}
