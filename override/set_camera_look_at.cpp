// sonar-override: psov3 .text:0x803D65FC seam
// The camera's view: the game's line, its look-at into the current matrix, and that matrix handed to the scene's view
// (seam/view.c) as the camera's.
#include "preburst_seam.h"

void set_camera_look_at(const Vec *eye, const Vec *target, const Vec *up) {
    C_MTXLookAt(*current_matrix, eye, up, target);
    preburst_view_camera(*current_matrix);
}
