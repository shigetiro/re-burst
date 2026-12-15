// sonar-override: psov3 .text:0x80068810 change
// Online split-screen (12-slot-safe): index view_yaw and view_pos by viewport index (0..3) rather than server
// client_id so arbitrary client slots (0..11) never collide or write out of bounds.
void TCameraCtrl::sync_split_view_slots(s32 view, s32 all_views) {
    s32 i;
    s32 id;
    if (camera_ctrl_instance != NULL) {
        id = get_nth_view_player_id(view);
        if (id != NO_ENTITY_ID && view >= 0 && view < ARRAY_COUNT(camera_ctrl_instance->view_yaw)) {
            camera_ctrl_instance->view_yaw[view] = camera_ctrl_instance->yaw;
            VecCopy(&camera_ctrl_instance->view_pos[view], &camera_ctrl_instance->pos);
        }
    }
    if (all_views != 0 && camera_ctrl_instance != NULL) {
        for (i = 0; i < ARRAY_COUNT(camera_ctrl_instance->view_yaw); i++) {
            camera_ctrl_instance->view_yaw[i] = camera_ctrl_instance->yaw;
            VecCopy(&camera_ctrl_instance->view_pos[i], &camera_ctrl_instance->pos);
        }
    }
}
