// sonar-override: psov3 .text:0x800ACFE8 portability
// The Moja's attack jump, as the game's own, with the movement helpers it calls given their Vec by value. The unit
// declares select_enemy_destination, copy_position_if_valid and enemy_pursue_point with the Vec as a pointer
// (TObjEneMoja.cpp, its declarations at the top), and the definitions take it by value (TObjChara.cpp). On the console
// CodeWarrior passed a Vec by value as the address of a copy, so the pointer the unit passed was read as the Vec; on
// the host a Vec by value goes in the vector registers, and the callee reads whatever they hold. Each call goes through
// the definition's own type, with the Vec the unit pointed at: a copy the unit never reads again, so the callee's
// changes to its Vec go nowhere as on the console. Found by GCC's LTO link (-Wlto-type-mismatch,
// tests/declarations.toml); retired when TObjEneMoja.cpp declares the three as TObjChara.cpp defines them.
void TObjEneMoja::update_attack_jump() {
    Vec delta;
    TObjPlayer *p;
    s32 i;
    f32 d;

    actorFlags |= 0x06000000;
    bodies->flags &= ~1;
    advance_animation();
    switch (phase) {
    case 0:
    default:
        apply_actor_gravity(this, 0, 0.0f);
        if (is_passing_frame(8.0f) != 0) {
            if (target != NULL) {
                Vec dest = target->body_center;
                if (reinterpret_cast<s32 (*)(TObjChara *, Vec, s32)>(select_enemy_destination)(this, dest, 1) != 0) {
                    Vec pos = body_center;
                    reinterpret_cast<s32 (*)(TObjChara *, Vec)>(copy_position_if_valid)(this, pos);
                    VecCopy(&delta, &move_destination);
                    subtract_vector(&delta, &body_center);
                    jumpSpeed = -20.0f + newton_sqrtf(delta.x * delta.x + delta.z * delta.z);
                    jumpSpeed = jumpSpeed / (12.0f / play_speed);
                    phase = 1;
                } else {
                    phase = 2;
                }
            } else {
                phase = 2;
            }
            spawn_particle_effect(&position, 0xF3);
            play_sound_effect(remap_sound_for_area(0x3A802), &position, 0, 0);
        }
        break;
    case 1:
        calc_velocity_toward_destination(this, move_origin, move_destination, jumpSpeed);
        move_with_wall_slide(this);
        if (is_passing_frame(20.0f) != 0) {
            phase = 2;
            for (i = 0; i < entity_table_count; i++) {
                p = TObjPlayer::get_player_data(i);
                if (p == NULL || (u16)p->get_entity_id() >= 0x1000) {
                    break;
                }
                if (obj_is_hit_receivable(p) != 0) {
                    d = horizontal_distance_squared(&p->body_center, &body_center);
                    if (d <= attack_params->get_damage_radius() * attack_params->get_damage_radius()) {
                        DirectAttackPayload hit;
                        hit.kind = 0;
                        hit.power = attack_params->get_atp_min();
                        f32 damage = p->receive_direct_attack(this, hit, 0, -1, -1);
                        p->apply_knockback_from_attacker(this, damage);
                    }
                    if (d <= 10000.0f && is_split_screen() == 0 && local_client_id == (u16)p->get_entity_id()) {
                        TCameraCtrl::set_shake_preset(0);
                    }
                }
            }
            spawn_particle_effect(&position, 0xCB);
            spawn_particle_effect(&position, 0xF0);
            play_sound_effect(remap_sound_for_area(0x3AD03), &position, 0, 0);
            play_effect_if_v2(-0x300);
        }
        break;
    case 2:
        apply_actor_gravity(this, 0, 0.0f);
        if (action_flags != 4) {
            actorFlags &= ~0x06200000;
            bodies->flags |= 1;
            attackSequence = -1;
            timer = 0;
        }
        break;
    }
}
