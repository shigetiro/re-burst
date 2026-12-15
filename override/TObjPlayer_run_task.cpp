// sonar-override: psov3 .text:0x801BB330 change
// Online split-screen: bind ActiveClientScope during local TObjPlayer::run_task updates so outbound packets and
// local_client_id checks resolve to the player being updated.
#include "online_split.h"

void TObjPlayer::run_task() {
    ActiveClientScope scope(control_state == CONTROL_STATE_LOCAL ? (int)get_entity_id() : -1);
    run_control_state_phases();
    update_subsystems();
    update_position_history();
    update_status_effects();
    run_action_state_phase(mode, PLAYER_ACTION_PHASE_UPDATE);
    advance_animation();
    calc_attach_pos();
    copy_position();
    calc_marker_position(&marker_position, this);
    if (test_actor_flags(ACTOR_FLAG_DEAD)) {
        refresh_collision_body_centers(this);
    } else if (!pk_state.is_enabled()) {
        switch (control_state) {
        case CONTROL_STATE_LOCAL:
            refresh_collision_body_centers(this);
            check_enemy_body_collisions(this);
            update_object_contact_flags();
            break;
        case CONTROL_STATE_SCRIPT:
        case CONTROL_STATE_REMOTE:
            refresh_collision_body_centers(this);
            break;
        case CONTROL_STATE_LOCAL_NPC:
            refresh_collision_body_centers(this);
            check_enemy_body_collisions(this);
            update_object_contact_flags();
            break;
        }
    } else {
        switch (control_state) {
        case CONTROL_STATE_LOCAL_NPC:
        case CONTROL_STATE_LOCAL:
            check_player_collisions();
            check_enemy_body_collisions(this);
            update_object_contact_flags();
            break;
        case CONTROL_STATE_REMOTE:
            if (check_flag(4)) {
                refresh_collision_body_centers(this);
            } else {
                check_player_collisions();
            }
            break;
        case CONTROL_STATE_SCRIPT:
            refresh_collision_body_centers(this);
            break;
        }
    }
    update_movement_effects();
    update_facing_vector();
}
