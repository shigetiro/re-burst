// sonar-override: psov3 .text:0x8006835C seam
// The camera's view after its update: the game's lines, its scissor offset recorded for the draws (seam/screen.c).
#include "preburst_seam.h"

void TCamera::post_update_view() {
    Vec look;
    Vec d;
    Vec *t;
    d.x = camera_ctrl_instance->tgt.x - camera_ctrl_instance->pos.x;
    d.y = camera_ctrl_instance->tgt.y - camera_ctrl_instance->pos.y;
    d.z = camera_ctrl_instance->tgt.z - camera_ctrl_instance->pos.z;
    if (vector_length(&d) == 0.0f) {
        normalize_vector(&d);
        camera_ctrl_instance->tgt.x = camera_ctrl_instance->pos.x;
        camera_ctrl_instance->tgt.y = camera_ctrl_instance->pos.y;
        camera_ctrl_instance->tgt.z = 1.0f + camera_ctrl_instance->pos.z;
    } else if (d.x == 0.0f && d.z == 0.0f) {
        camera_ctrl_instance->tgt.z += 0.01f;
        d.z = 1.0f;
    }
    direction_to_pitch_yaw(&d, &camera_ctrl_instance->pitch, &camera_ctrl_instance->yaw);
    t = camera_ctrl_instance->get_target();
    look.x = camera_ctrl_instance->tgt.x + t->x;
    look.y = camera_ctrl_instance->tgt.y + t->y;
    look.z = camera_ctrl_instance->tgt.z + t->z;
    set_camera_look_at(&camera_ctrl_instance->pos, &look, &TCameraCtrl::up_vector);
    ninja_camera.px = camera_ctrl_instance->pos.x;
    ninja_camera.py = camera_ctrl_instance->pos.y;
    ninja_camera.pz = camera_ctrl_instance->pos.z;
    if (TCameraCtrl::view_state.flags & CAMERA_VIEW_FLAG_VIEW_PARAMS_APPLIED) {
        preburst_draw_scissor_offset((s32) - (TCameraCtrl::view_params.screen.projection.center_x - 320.0f),
                                     (s32) - (TCameraCtrl::view_params.screen.projection.center_y - 240.0f));
        set_screen_center(TCameraCtrl::view_params.screen.projection.center_x,
                          TCameraCtrl::view_params.screen.projection.center_y);
        set_viewport_scissor(2, &TCameraCtrl::view_params.scissor);
    }
}
