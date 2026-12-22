// sonar-override: psov3 .text:0x800AE18C portability
// On Windows x64 ABI, passing the extra BattleMovementParams * before f32 speed, f32 step shifts speed out of xmm3 and
// onto the stack, so enemy_pursue_point reads garbage in xmm3 as speed and speed as step. Call through the real
// 5-argument signature on _WIN32 while keeping the original call elsewhere for Linux's tests/declarations.toml.
// Retired once pso-decomp matches TObjAction.cpp's 5-argument enemy_pursue_point signature.
void TObjEneMoja::update_approach_state() {
    TObjAction *t;
    switch (phase) {
    case APPROACH_PHASE_START:
        apply_actor_gravity(this, 0, 0.0f);
        if (is_passing_frame(0.0f)) {
            play_sound_effect(remap_sound_for_area(0x3AD0A), &position, 0, 0);
            play_effect_if_v2(-0x200);
        }
        if (action_flags != 0x20U) {
            set_override_speed(moja_battle_movement_params[variant]->values.floats[3]);
            requested_action = 2;
            if (select_enemy_destination(this, target->body_center, 1) != 0) {
                copy_position_if_valid(this, body_center);
            }
            phase = APPROACH_PHASE_PURSUE;
            roar = 0;
            timer = 150;
        }
        break;
    case APPROACH_PHASE_PURSUE:
    default:
        t = target;
        if (t != NULL) {
#if defined(_WIN32)
            if (movementParameters->search_range * movementParameters->search_range <
                ((f32 (*)(TObjEnemy *, s32, Vec, f32, f32))enemy_pursue_point)(
                    this, movementParameters->turn_speed, t->body_center,
                    moja_battle_movement_params[variant]->values.floats[2], 30.0f)) {
#else
            if (movementParameters->search_range * movementParameters->search_range <
                enemy_pursue_point(this, movementParameters->turn_speed, t->body_center,
                                   moja_battle_movement_params[variant],
                                   moja_battle_movement_params[variant]->values.floats[2], 30.0f)) {
#endif
                target = NULL;
            }
            if (horizontal_distance_squared(&move_destination, &position) <
                    (movementParameters->move_speed + bodies->radius) *
                        (movementParameters->move_speed + bodies->radius) ||
                --timer < 0) {
                attackSequence = 0;
            }
        }
        if (is_passing_frame(4.0f) || is_passing_frame(19.0f)) {
            play_sound_effect(remap_sound_for_area(0x3A801), &position, 0, 0);
            play_effect_if_v2(-0x400);
        }
        break;
    }
    advance_animation();
    update_collisions();
}
