// sonar-override: psov3 .text:0x800A5DC4 portability
// On Windows x64 ABI, passing the extra f32 *params before f32 speed shifts speed from stack slot 4 to slot 5, so
// enemy_move_toward reads the pointer bits as speed. Call through the real 5-argument signature on _WIN32 while
// keeping the original call elsewhere so Linux's preburst_declarations (tests/declarations.toml) matches unchanged.
// Retired once pso-decomp matches TObjAction.cpp's 5-argument enemy_move_toward signature.
void TObjEneSaver::update_move_toward_target() {
    f32 reach;
    f32 dist;
    TObjAction *t;
    bodies->flags |= COLLISION_BODY_ENABLED;
    actorFlags &= 0xF9DBFFFF;
    t = target;
    if (t != NULL) {
        switch (phase) {
        case MOVE_TOWARD_TARGET_PHASE_PICK_DESTINATION: {
            if (select_enemy_destination(this, t->body_center, 1) != 0) {
                set_override_speed(saver_battle_movement_params[3]);
                phase = MOVE_TOWARD_TARGET_PHASE_APPROACH;
                copy_position_if_valid(this, body_center);
                apply_actor_gravity(this, NULL, 0.0f);
            }
            break;
        }
        case MOVE_TOWARD_TARGET_PHASE_APPROACH: {
#if defined(_WIN32)
            ((f32 (*)(TObjEnemy *, s32, Vec, s32, f32))enemy_move_toward)(this, movementParameters->turn_speed,
                                                                          t->body_center, 0,
                                                                          saver_battle_movement_params[2]);
#else
            enemy_move_toward(this, movementParameters->turn_speed, t->body_center, 0, saver_battle_movement_params,
                              saver_battle_movement_params[2]);
#endif
            dist = horizontal_distance_squared(&move_destination, &position);
            if (dist < 22500.0f) {
                state_flags &= ~0x10;
            } else {
                state_flags |= 0x10;
            }
            reach = movementParameters->move_speed + bodies->radius;
            if (dist < (reach * reach)) {
                phase = MOVE_TOWARD_TARGET_PHASE_ARRIVE;
            }
            break;
        }
        case MOVE_TOWARD_TARGET_PHASE_ARRIVE:
            state_flags &= ~0x10;
            phase = MOVE_TOWARD_TARGET_PHASE_PICK_DESTINATION;
            break;
        }
        advance_animation();
        turn_toward_target();
        check_player_collisions();
        check_enemy_body_collisions(this);
        minimap_render_dot(&position, RADAR_ENEMY_COLOR, 1, 0);
        submit_cursor_candidate(this, -1);
    }
}
