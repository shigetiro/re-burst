// sonar-override: psov3 .text:0x800AE18C portability
// The Moja's approach state, as the game's own, with the movement helpers it calls given their Vec by value. The unit
// declares select_enemy_destination, copy_position_if_valid and enemy_pursue_point with the Vec as a pointer
// (TObjEneMoja.cpp, its declarations at the top), and the definitions take it by value (TObjChara.cpp). On the console
// CodeWarrior passed a Vec by value as the address of a copy, so the pointer the unit passed was read as the Vec; on
// the host a Vec by value goes in the vector registers, and the callee reads whatever they hold. Each call goes through
// the definition's own type, with the Vec the unit pointed at: a copy the unit never reads again, so the callee's
// changes to its Vec go nowhere as on the console. enemy_pursue_point's unit also passes the behavior parameters as a
// pointer the definition has no parameter for; on the console it went in a register the callee never read, and the two
// floats after it in the float registers the definition reads, so here they are its speed and step. Found by GCC's LTO
// link (-Wlto-type-mismatch, tests/declarations.toml); retired when TObjEneMoja.cpp declares the three as TObjChara.cpp
// defines them.
void TObjEneMoja::update_approach_state() {
    BattleMovementParams *params;
    TObjChara *t;
    switch (phase) {
    case 0:
        apply_actor_gravity(this, 0, 0.0f);
        if (is_passing_frame(0.0f) != 0) {
            play_sound_effect(remap_sound_for_area(0x3AD0A), &position, 0, 0);
            play_effect_if_v2(-0x200);
        }
        if (action_flags != 0x20U) {
            set_override_speed(moja_behavior_params[variant]->values.floats[3]);
            requested_action = 2;
            {
            Vec v = target->body_center;
            if (reinterpret_cast<s32 (*)(TObjChara *, Vec, s32)>(select_enemy_destination)(this, v, 1) != 0) {
                Vec v2 = body_center;
                reinterpret_cast<s32 (*)(TObjChara *, Vec)>(copy_position_if_valid)(this, v2);
            }
            }
            phase = 1;
            roar = 0;
            timer = 0x96;
        }
        break;
    case 1:
    default:
        t = target;
        if (t != NULL) {
            Vec v3 = t->body_center;
            params = moja_behavior_params[variant];
            if (movementParameters->search_range * movementParameters->search_range < reinterpret_cast<f32 (*)(TObjEnemy *, s32, Vec, f32, f32)>(enemy_pursue_point)(this, movementParameters->turn_speed, v3, params->values.floats[2], 30.0f)) {
                target = NULL;
            }
            if (horizontal_distance_squared(&move_destination, &position) < (movementParameters->move_speed + bodies->radius) * (movementParameters->move_speed + bodies->radius)
                || --timer < 0) {
                attackSequence = 0;
            }
        }
        if (is_passing_frame(4.0f) != 0 || is_passing_frame(19.0f) != 0) {
            play_sound_effect(remap_sound_for_area(0x3A801), &position, 0, 0);
            play_effect_if_v2(-0x400);
        }
        break;
    }
    advance_animation();
    update_collisions();
}
