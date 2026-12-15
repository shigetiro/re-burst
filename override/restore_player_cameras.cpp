// sonar-override: psov3 .text:0x80069DA8 change
// Online split-screen: iterate local seats (via OnlineSplitSeatMap) when restoring split-screen cameras so non-zero
// and 12-slot server client_ids bind to their own views without picking up remote players.
#include "online_split.h"

s32 restore_player_cameras(void) {
    s32 client;
    TObjPlayer *player;
    if (TCameraCtrl::view_state.flags & CAMERA_VIEW_FLAG_MODE_FORCED) {
        TCameraCtrl::view_state.flags &= ~CAMERA_VIEW_FLAG_MODE_FORCED;
        if (TCameraCtrl::get_active_controller() == CAMERA_MODE_SCRIPTED &&
            camera_controller_registry[CAMERA_MODE_SCRIPTED] != NULL && scripted_camera_saved_fov != 0) {
            camera_controller_registry[CAMERA_MODE_SCRIPTED]->fov = scripted_camera_saved_fov;
        }
        TCameraCtrl::view_state.flags |= CAMERA_VIEW_FLAG_RESTORE;
    }
    if (is_split_screen()) {
        if (online_split_is_in_game()) {
            const int count = online_split_seat_count();
            for (int s = 0; s < count; ++s) {
                const int cid = online_split_seat_to_client(s);
                if (cid >= 0) {
                    player = get_player_by_client_id(cid);
                    if (player != NULL) {
                        reset_cameras_to_actor(player, 0);
                    }
                }
            }
        } else {
            for (client = 0; client < 4; client++) {
                player = get_player_by_client_id(client);
                if (player != NULL) {
                    reset_cameras_to_actor(player, 0);
                }
            }
        }
    } else {
        player = get_player_by_client_id(local_client_id);
        if (player != NULL) {
            reset_cameras_to_actor(player, 0);
        }
    }
    return 0;
}
