// sonar-override: psov3 .text:0x8006D6DC change
// Optional modern right-stick (C-Stick) free camera (port.input.free_camera, seam/camera_mouse.cpp).
// When the setting is off, runs the console's exact follow motion logic. When on, each viewport steers yaw/pitch with
// its own controller port's C-Stick and skips automatic idle/moving recentering while L continues to recenter.
#include "preburst_seam.h"

void TCameraFollow::update_follow_motion_state() {
    if (preburst_free_camera_enabled() || (preburst_mouse_controls_enabled() && !is_split_screen())) {
        s32 view = is_split_screen() ? TCameraCtrl::get_camera_no() : 0;
        s32 player_id = TCameraCtrl::get_nth_view_player_id(view);
        TObjPlayer *player = get_player_by_client_id(player_id);
        s32 port = (player != NULL) ? player->get_controller_port() : view;
        if (port < 0 || port >= 4) {
            port = 0;
        }
        s32 next_yaw = yaw;
        f32 next_y = eye_offset.y;
        f32 next_z = eye_offset.z;
        if (preburst_camera_free_step(view, port, close_up, &next_yaw, &next_y, &next_z) != 0) {
            idle_frames = 0;
            yaw = next_yaw;
            set_target_yaw(next_yaw);
            eye_offset.y = next_y;
            eye_offset.z = next_z;
            return;
        }
    }

    Vec d;
    s32 rate;
    u32 actor_flags;
    s32 follow;
    s32 moving;
    s32 locked_on;
    Vec *prev = this->actor->get_prev_position_ptr();
    Vec *pos = this->actor->get_position_ptr();
    TLockOnCursor *cursor;
    TObjPlayer *player;
    if (prev == NULL || pos == NULL) {
        return;
    }
    {
        d.x = pos->x - prev->x;
        d.y = pos->y - prev->y;
        d.z = pos->z - prev->z;
        if (vec_squared_length(&d) < 0.25f) {
            moving = 0;
        } else {
            moving = 1;
        }
        switch (motion_state) {
        case MOTION_STATE_STILL:
            if (moving != 0) {
                motion_state = MOTION_STATE_MOVING;
            }
            player = this->actor;
            actor_flags = player->actorFlags;
            if ((actor_flags & ACTOR_FLAG_TARGET_NEAR) || (actor_flags & ACTOR_STATUS_FREEZE) ||
                (player->mode == PLAYER_ACTION_TECHNIQUE)) {
                idle_frames = 0;
            }
            if (idle_frames > 250) {
                motion_state = MOTION_STATE_RECENTERING;
                return;
            }
            break;
        case MOTION_STATE_MOVING:
            idle_frames = 0;
            follow = follow_flags;
            if (follow & FOLLOW_FLAG_OBSTRUCTED) {
                if (follow & FOLLOW_FLAG_OBSTRUCTED_CLOSE) {
                    eye_rate = 0.05f;
                    yaw = approach_camera_angle(yaw, get_target_yaw(), ANGLE_DEGREES(2));
                } else {
                    eye_rate = 0.67f;
                    set_target_yaw(this->actor->rotation.y + ANGLE_DEGREES(180));
                    yaw = this->actor->rotation.y + ANGLE_DEGREES(180);
                }
            } else {
                rate = (follow & FOLLOW_FLAG_EYE_FAR) ? 2 : 5;
                locked_on = 0;
                cursor = this->actor->lock_on_cursor;
                if ((cursor != NULL) && (cursor->nearest_target.published_target_id != NO_ENTITY_ID) &&
                    (cursor->nearest_target.published_target_dist <= 4900.0f)) {
                    locked_on = 1;
                }
                if (locked_on == 0) {
                    yaw = approach_camera_angle(yaw, get_target_yaw(), rate);
                }
            }
            if (moving == 0) {
                motion_state = MOTION_STATE_STILL;
                return;
            }
            break;
        case MOTION_STATE_RECENTERING:
            set_target_yaw(this->actor->rotation.y + ANGLE_DEGREES(180));
            yaw = approach_camera_angle(yaw, get_target_yaw(), 3);
            if (moving != 0) {
                motion_state = MOTION_STATE_MOVING;
                idle_frames = 0;
            }
            break;
        }
    }
}
