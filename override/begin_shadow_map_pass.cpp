// sonar-override: psov3 .text:0x80083D54 seam
// The shadow pass's start: the game's lines, its viewport, scissor and light's frustum recorded for the draws
// (seam/screen.c), the viewport and projection kept in GX's state as well, and the light's view handed to the shadow
// pass's views (seam/view.c), so the casters draw into the shadow map's square in a view of their own. Nothing retires
// it: it is the shadow pass's seam.
#include "preburst_seam.h"

void begin_shadow_map_pass() {
    Mtx44 proj;
    Vec dir;
    f32 top;
    f32 left;
    if (is_split_screen()) {
        return;
    }
    TObjPlayer::request_shadow_pass();
    if (!is_shadow_pass_active()) {
        return;
    }
    TCameraCtrl::restore_full_screen_view();
    if (camera_ctrl_instance == 0) {
        return;
    }
    dir.x = camera_ctrl_instance->tgt.x - camera_ctrl_instance->pos.x;
    dir.y = camera_ctrl_instance->tgt.y - camera_ctrl_instance->pos.y;
    dir.z = camera_ctrl_instance->tgt.z - camera_ctrl_instance->pos.z;
    if (0.0f != vec_squared_length(&dir)) {
        normalize_vector(&dir);
        shadow_light_position.x = __fmadds(0.4f, 256.0f * dir.x, camera_ctrl_instance->pos.x);
        shadow_light_position.y = camera_ctrl_instance->pos.y;
        shadow_light_position.z = __fmadds(0.4f, 256.0f * dir.z, camera_ctrl_instance->pos.z);
    } else {
        shadow_light_position.x = 0.0f;
        shadow_light_position.y = 0.0f;
        shadow_light_position.z = 0.0f;
    }
    push_matrix();
    GXSetViewport(0.0f, 0.0f, 256.0f, 256.0f, 0.0f, 1.0f);
    preburst_draw_viewport(0.0f, 0.0f, 256.0f, 256.0f, 0.0f, 1.0f);
    preburst_draw_scissor(1, 1, 254, 254);
    top = 2.1f;
    left = -2.1f;
    C_MTXFrustum(proj, top, -top, left, -left, 500.0f, 20000.0f);
    GXSetProjection(proj, GX_PERSPECTIVE);
    preburst_draw_projection(proj, GX_FALSE);
    set_light_ambient_color(1.0f, 1.0f, 1.0f);
    submit_light0(0, 0);
    load_gx_light_slot(0);
    push_identity_matrix_ps();
    translate_current_matrix_ps(0.0f, 0.0f, -15000.0f);
    rotate_current_matrix_x_ps(0x3800);
    translate_current_matrix_ps(-shadow_light_position.x, -shadow_light_position.y, -shadow_light_position.z);
    preburst_view_shadow_begin(*current_matrix);
    set_ginja_draw_flags(2);
}
