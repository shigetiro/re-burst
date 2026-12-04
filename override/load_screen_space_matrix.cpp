// sonar-override: psov3 .text:0x803E20B0 seam
// The screen's position matrix, from the scene's projection: the game's lines, the matrix recorded for the draws
// (seam/screen.c).
#include "preburst_seam.h"

void load_screen_space_matrix(void) {
    Mtx34 m;
    f32 z;
    f32 s;

    PSMTXIdentity(m);
    z = scene_projection_state.inv_screen_scale;
    s = scene_projection_state.aspect / ((f32)active_gx_render_mode->fbWidth / (f32)active_gx_render_mode->efbHeight);
    m[0][0] = -z * s;
    m[0][2] = s * ((0.5f * (f32)active_gx_render_mode->fbWidth) * z);
    m[1][1] = z;
    m[1][2] = (0.5f * (f32)(-active_gx_render_mode->efbHeight)) * z;
    preburst_draw_position_matrix(m);
}
