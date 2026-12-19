// sonar-override: psov3 .text:0x800837D4 seam
// The projected texture matrix 0 of the shared capture texture for cloaked enemies, stealth items and traps: the
// game's lines, its projection widened and moved with the widened capture (preburst_view_capture_aspect,
// preburst_view_capture_offset) so stealth refraction aligns with the widened scene behind it.
#include "preburst_seam.h"

void load_projection_tex_matrix(s32 angle_y) {
    GC_Mtx mtx;
    f32 x;
    f32 y;
    f32 fov_y;
    if (!is_split_screen()) {
        calc_projection_screen_offset(&x, &y);
        push_matrix();
        rotate_matrix_y(0, angle_y);
        fov_y = (f32)(0.0054931640625 * calc_camera_vertical_fov());
        const f32 aspect = preburst_view_capture_aspect(1.1333334f);
        if (TCameraCtrl::is_view_offset()) {
            preburst_view_capture_offset(&x, &y);
            C_MTXLightPerspective(mtx, fov_y, aspect, 0.5f, -0.5f, 0.5f - x, 0.5f - y);
        } else {
            C_MTXLightPerspective(mtx, fov_y, aspect, 0.5f, -0.5f, 0.5f, 0.5f);
        }
        PSMTXConcat(mtx, *current_matrix, *current_matrix);
        load_current_tex_matrix(0);
        pop_matrix();
        load_current_pos_matrix(0);
    }
}
