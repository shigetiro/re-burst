// sonar-override: psov3 .text:0x800AD3D8 portability
// The Moja's technique state, as the game's own, with the movement helpers it calls given their Vec by value. The unit
// declares select_enemy_destination, copy_position_if_valid and enemy_pursue_point with the Vec as a pointer
// (TObjEneMoja.cpp, its declarations at the top), and the definitions take it by value (TObjChara.cpp). On the console
// CodeWarrior passed a Vec by value as the address of a copy, so the pointer the unit passed was read as the Vec; on
// the host a Vec by value goes in the vector registers, and the callee reads whatever they hold. Each call goes through
// the definition's own type, with the Vec the unit pointed at: a copy the unit never reads again, so the callee's
// changes to its Vec go nowhere as on the console. Found by GCC's LTO link (-Wlto-type-mismatch,
// tests/declarations.toml); retired when TObjEneMoja.cpp declares the three as TObjChara.cpp defines them.
void TObjEneMoja::update_technique_state() {
    Vec dir;
    Vec pos;
    Angle3 ang;
    s32 ang2;
    void *obj;
    TObjPlayer *p;
    s32 a;
    u16 id;
    id = targetId;
    if (id < 0x1000) {
        p = get_player_by_client_id(id);
        if (p != NULL && p->get_floor() == get_current_floor() &&
            get_room() == p->get_room()) {
            target = p;
        } else {
            target = NULL;
        }
    } else if (id < 0x4000) {
        target = get_enemy_entity(id);
    } else {
        targetId = 0xFFFF;
        target = NULL;
    }
    advance_animation();
    switch (phase) {
    case 0:
    default:
        if (target == NULL) {
            phase = 2;
            attackSequence = -1;
            actorFlags &= 0xFFDFFFFF;
        } else {
            Vec dest = target->body_center;
            if (reinterpret_cast<s32 (*)(TObjChara *, Vec, s32)>(select_enemy_destination)(this, dest, 1) != 0) {
                Vec cur = body_center;
                reinterpret_cast<s32 (*)(TObjChara *, Vec)>(copy_position_if_valid)(this, cur);
                a = enemy_turn_toward_dest(movementParameters->turn_speed);
                enemy_set_heading_velocity(movementParameters->move_speed, this, rotation.y);
                move_with_wall_slide(this);
            } else {
                VecCopy(&dir, (const Vec *)&target->body_center);
                subtract_vector(&dir, &body_center);
                a = turn_toward_direction(movementParameters->turn_speed, &dir);
            }
            if (a < 0x100) {
                phase = 1;
                requested_action = 4;
            } else {
                requested_action = 2;
            }
        }
        break;
    case 1:
        if (is_passing_frame(22.0f) != 0) {
            pos.x = 0.0f;
            pos.y = 3.0f;
            pos.z = 17.0f;
            push_matrix_from(identity_matrix);
            rotate_matrix_y(0, rotation.y);
            rotate_vector_by_matrix(0, &pos, &pos);
            pop_matrices(1);
            vec3_add_to(&pos, &body_center);
            if (target != NULL) {
                VecCopy(&dir, (const Vec *)&target->body_center);
                subtract_vector(&dir, &body_center);
                ang2 = turn_toward_direction(movementParameters->turn_speed, &dir);
            } else {
                ang2 = attack_params->get_attack_angle();
            }
            if (game_difficulty_selection == 3) {
                switch (variant) {
                case 1:
                    if (ang2 < attack_params->get_attack_angle() / 2 && target != NULL) {
                        TTecMegid::create(this, &pos, &target->body_center, calc_technique_level());
                    } else {
                        TTecMegid::create_ex(this, &pos, rotation.y, calc_technique_level());
                    }
                    play_sound_effect(0x4002A60B, &pos, 0, 0);
                    break;
                default:
                    spawn_particle_effect(&pos, 0xB9);
                    spawn_particle_effect(&pos, 0xBA);
                    if (ang2 < attack_params->get_attack_angle() / 2) {
                        if (normalize_vector_safe(&dir) < 0.00001f) {
                            dir.y = dir.x = 0.0f;
                            dir.z = 1.0f;
                            push_matrix_from(identity_matrix);
                            rotate_matrix_y(0, rotation.y);
                            rotate_vector_by_matrix(0, &dir, &dir);
                            pop_matrix();
                        }
                        if (target != NULL) {
                            DirectAttackPayload hit;
                            hit.kind = 3;
                            hit.power = 20.0f * (f32) calc_technique_level() + 240.0f;
                            target->receive_direct_attack(this, hit, 0, -1, -1);
                        }
                    } else {
                        dir.y = dir.x = 0.0f;
                        dir.z = 1.0f;
                        push_matrix_from(identity_matrix);
                        rotate_matrix_y(0, rotation.y);
                        rotate_vector_by_matrix(0, &dir, &dir);
                        pop_matrix();
                    }
                    new TTecZondeEff(tl_07, &pos, &dir, 0x14000000, 20, (f32)(attack_params->get_attack_range()), 1.8f);
                    play_sound_effect(0x4002A408, &pos, 0, 0);
                    break;
                }
            } else {
                switch (variant) {
                case 1:
                    TTecGiBarta::create_ex(this, &pos, rotation.y, calc_technique_level());
                    break;
                default:
                    if (ang2 < attack_params->get_attack_angle() / 2 && target != NULL) {
                        TTecFoie::create_ex(this, &pos, &target->body_center, calc_technique_level());
                    } else {
                        TTecFoie::create(this, &pos, rotation.y, calc_technique_level());
                    }
                    break;
                }
                dir.y = dir.x = 0.0f;
                dir.z = 1.0f;
                push_matrix_from(identity_matrix);
                rotate_matrix_y(0, rotation.y);
                rotate_vector_by_matrix(0, &dir, &dir);
                pop_matrices(1);
                {
                    f32 xx = dir.x * dir.x;
                    f32 yy = dir.y * dir.y;
                    ang.x = (s32) (10430.38043493439 * atan2_float(dir.z, newton_sqrtf(xx + yy)));
                }
                ang.y = 0;
                ang.z = -(s32) (10430.38043493439 * atan2_float(dir.x, dir.y));
                spawn_directional_particle(&pos, &ang, 0xCC);
                play_sound_effect(remap_sound_for_area(0x3E405), &pos, 0, 0);
            }
        }
        if (action_flags != 4) {
            phase = 2;
            timer = 30;
        }
        break;
    case 2:
        attackSequence++;
        if (attackSequence >= 2) {
            attackSequence = -1;
            actorFlags &= 0xFFDFFFFF;
        } else {
            phase = 0;
            timer = 0;
        }
        break;
    }
    apply_actor_gravity(this, (s32 *)(0), 0.0f);
    update_collisions();
}
