// sonar-override: psov3 .text:0x800BD4D8 portability
// A player the charge hits is kept in hit_targets[i], written as this + i * 4 + 0x3D4, the console's offset of
// hit_targets in its 0x404-byte TObjGrass, while the test before it reads the member; on the host the member is
// elsewhere, so the write landed in another member and the test never saw it, and the charge would hit each player
// again on each frame (step 16d, found with Olga Flow's strips, override/Boss6ScrollStrips_scroll_strips_uv.cpp; no
// floor 16d ran reaches a Grass Assassin's charge). It is written as hit_targets[i]. Retired when pso-decomp writes the
// member (reports/pso-decomp-16d-e8000a1d.md). Everything else is the game's.
void TObjGrass::update_charge_attack() {
    if (this->targetId < 0x1000) {
        TObjPlayer *p = get_player_by_client_id(this->targetId);
        if (p != NULL && p->get_floor() == get_current_floor()) {
            this->target = p;
        } else {
            this->target = NULL;
        }
    } else {
        this->targetId = 0xFFFF;
        this->target = NULL;
    }
    this->clear_actor_flags(0x40000);
    if (this->target == NULL) {
        this->targetId = 0xFFFF;
        this->clear_actor_flags(0x4202000);
        this->timer = 0;
        return;
    }
    switch (this->phase) {
    default:
        this->phase = 0;
    case 0:
        this->clear_actor_flags(0x4000000);
        this->clear_player_status_flag(0, 0x80);
        play_persistent_sound(this->remap_sound_for_area(0x4003A801), this, &this->position, 0, 0);
        play_effect_if_v2(-0x200);
        this->play_speed = (2.0f) * this->action_table[this->requested_action].speed;
        this->advance_animation();
        apply_actor_gravity(this, (s32 *)(0), (0.0f));
        if (this->target != NULL) {
            Vec v;
            s32 d;
            VecCopy(&v, &this->target->body_center);
            subtract_vector(&v, &this->body_center);
            d = this->turn_toward_direction((s32)((2.0f) * (f32)this->movementParameters->turn_speed), &v);
            if (d < this->attack_params->get_attack_angle()) {
                s32 ang = (s32)((10430.38043493439) * atan2_float(v.x, v.z));
                this->charge_distance = (3e+01f) + (newton_sqrtf(TObjPlayer::calc_distance_to_client(this, this->targetId, NULL)) + this->get_collision_body_radius(0));
                if (this->charge_distance < (1e+02f)) {
                    this->charge_distance = (1e+02f);
                }
                v.z = (0.0f);
                v.x = (0.0f);
                v.z = this->charge_distance;
                push_matrix_from(identity_matrix);
                rotate_matrix_y(0, ang);
                rotate_vector_by_matrix(0, &v, &v);
                pop_matrices(1);
                vec3_add_to(&v, &this->body_center);
                if (select_enemy_destination(this, v, 1) != 0 || select_enemy_destination(this, this->target->body_center, 1) != 0) {
                    this->phase = 3;
                    this->requested_action = 7;
                    this->set_actor_flags(0x4000000);
                    this->set_indexed_flags(0, 0x80);
                    copy_position_if_valid(this, this->body_center);
                    play_sound_effect(this->remap_sound_for_area(0x4003A806), &this->position, 0, 0);
                    play_effect_if_v2(-0x200);
                } else {
                    if (this->targetId == 0xFFFF) {
                        this->target = NULL;
                    } else {
                        this->phase = 2;
                        this->requested_action = 0;
                        this->timer = 0x5A;
                    }
                    clear_hit_targets();
                }
            }
        }
        break;
    case 3:
        this->set_actor_flags(0x4000000);
        this->set_indexed_flags(0, 0x80);
        this->advance_animation();
        apply_actor_gravity(this, (s32 *)(0), (0.0f));
        if (this->action_flags != 0x20) {
            this->phase = 1;
            this->requested_action = 1;
            this->clear_actor_flags(0x4000000);
            this->clear_player_status_flag(0, 0x80);
        }
        break;
    case 1: {
        s32 i;
        this->clear_actor_flags(0x4000000);
        this->clear_player_status_flag(0, 0x80);
        this->play_speed = (2.0f) * this->action_table[this->requested_action].speed;
        this->advance_animation();
        for (i = 0; i < 12; i++) {
            if (this->hit_targets[i] == NULL) {
                TObjChara *p = TObjPlayer::get_player_data(i);
                if (p == NULL) {
                    break;
                }
                if ((u16)p->get_entity_id() >= 0x1000) {
                    break;
                }
                if (obj_is_hit_receivable(p) && this->find_actor_body_contact(p, (f32)((1e+04f))) != 0 &&
                    p->select_melee_contact_body(this, (1.0f)) != 0) {
                    f32 dmg = p->receive_physical_attack(this, (1.0f));
                    p->set_actor_flags(0x400);
                    p->apply_knockback_from_attacker(this, (2.0f) * dmg);
                    if (!is_split_screen() && local_client_id == (u16)p->get_entity_id()) {
                        TCameraCtrl::set_shake_preset(1);
                    }
                    this->hit_targets[i] = p;
                }
            }
        }
        if (this->target != NULL) {
            EnemyMoveParams *prm = this->movementParameters;
            f32 spd = (2.0f) * prm->move_speed;
            f32 d2;
            f32 t;
            if (enable_v2_features == 1 && game_difficulty_selection == 3) {
                spd *= (2.0f);
            }
            this->enemy_turn_toward_dest((s32)((2.0f) * (f32)prm->turn_speed));
            enemy_set_heading_velocity(spd, this, this->rotation.y);
            move_with_wall_slide(this);
            d2 = horizontal_distance_squared(&this->move_destination, &this->body_center);
            if (this->targetId == 0xFFFF) {
                this->lost_target_frames++;
            }
            t = spd + this->bodies->radius;
            if (d2 < t * t || this->movementParameters->search_range * this->movementParameters->search_range < d2 || (1.5e+02f) < (f32)this->lost_target_frames) {
                if (this->targetId == 0xFFFF) {
                    this->target = NULL;
                } else {
                    this->phase = 2;
                    this->requested_action = 0;
                    this->timer = 0x5A;
                }
                clear_hit_targets();
                this->lost_target_frames = 0;
            }
        }
        play_persistent_sound(this->remap_sound_for_area(0x4003A300), this, &this->position, 0, 0);
        if (this->view_detail != 0) {
            Vec w;
            Angle3 ang;
            w.y = (0.0f);
            w.x = (0.0f);
            w.z = (4.0f);
            push_matrix_from(identity_matrix);
            rotate_matrix_y(0, this->rotation.y);
            rotate_vector_by_matrix(0, &w, &w);
            pop_matrix();
            vec3_add_to(&this->camera_vec, &w);
            ang.x = -(s32)((10430.38043493439) * atan2_float(this->velocity.z, newton_sqrtf(this->velocity.x * this->velocity.x)));
            ang.y = 0;
            ang.z = (s32)((10430.38043493439) * atan2_float(this->velocity.x, (0.0f)));
            spawn_directional_particle(&this->camera_vec, &ang, 0x150);
        }
        break;
    }
    case 2:
        this->clear_actor_flags(0x4000000);
        this->clear_player_status_flag(0, 0x80);
        this->play_speed = (2.0f) * this->action_table[this->requested_action].speed;
        this->advance_animation();
        apply_actor_gravity(this, (s32 *)(0), (0.0f));
        this->timer--;
        if (this->timer < 0) {
            this->clear_actor_flags(0x200000);
            this->timer = 0;
            this->targetId = 0xFFFF;
            this->target = NULL;
        }
        break;
    }
    this->refresh_collision_body_centers();
    minimap_render_dot(&this->position, -0x5DB4, 1, 0);
}
