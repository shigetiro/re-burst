// sonar-override: psov3 .text:0x80148F30 change
// Online split-screen: keep NPC interactions enabled under Online world rules even when split-screen views are active.
#include "pso/system/GameModeQueries.h"

void TObjNpcBase::run_task() {
    s32 on_flag;
    s32 off_flag;
    TQuestTask *root;
    if (disp_on_flag <= 0 && disp_off_flag <= 0) {
        visible = 1;
        set_collision_body_flags(0, COLLISION_BODY_ENABLED);
    } else {
        if (uses_area_flags == 0) {
            root = quest_mission_manager;
        } else {
            root = quest_area_manager;
        }
        on_flag = disp_on_flag;
        if (on_flag > 0) {
            if (TQuestThread::get_register(root, on_flag) != 0) {
                visible = 1;
                set_collision_body_flags(0, COLLISION_BODY_ENABLED);
            } else {
                visible = 0;
                clear_collision_body_flags(0, COLLISION_BODY_ENABLED);
            }
        }
        off_flag = disp_off_flag;
        if ((off_flag > 0) && (TQuestThread::get_register(root, off_flag) != 0)) {
            visible = 0;
            clear_collision_body_flags(0, COLLISION_BODY_ENABLED);
        }
    }
    switch (mode) {
    case MODE_IDLE:
        update_idle();
        break;
    case MODE_STANDING:
        update_standing();
        break;
    case MODE_WANDERING:
        update_wandering();
        break;
    case MODE_CONVERSATION:
        update_conversation();
        break;
    }
    advance_animation();
    update_prev_position();
    copy_position();
    if (message_label > 0 && (!is_split_screen_active() || is_online())) {
        submit_cursor_candidate(this, -1);
    }
    clear_actor_flags(0x1B3FU);
}
