// sonar-override: psov3 .text:0x800E5F64 portability
// TObjEneMe3Shinowa's forward attack state, as the game's own, with its two trail points in one array. The original
// transforms the sampled pair into edge_a with matrix_mult_vec_array(NULL, entry, &edge_a, 2), which writes two Vecs
// from edge_a's address, and passes edge_b as the second point: the console's frame held edge_a at 20(r1) and edge_b at
// 32(r1), right after it, so the second write landed in edge_b. A host compiler lays the locals out its own way: GCC's
// stack protector stopped the port at a Booma's claw trail in Forest 1 ("stack smashing detected"), the same write as
// here. Here the pair is one array, the console's layout made explicit. Retired by the decompilation declaring the two
// points as one Vec array, as TObjEneMoja's and TObjEneBm9Mericarol's trails already are, once that still matches.
void TObjEneMe3Shinowa::state_f_attack(s32 reason) {
    Vec pts[2];
    Vec v;
    f32 d;
    s32 angle;
    Vec *entry;
    switch (reason) {
    case 4:
        this->requested_action = 5;
        this->set_next_mode(4);
        this->clear_intangible();
        this->behavior_flags &= ~3;
        this->behavior_flags |= 0x10000;
        this->state_step = 0;
        this->move_speed = 0.0f;
        this->attack_traces[0]->clear_segments();
        this->set_active();
        break;
    case 3:
        if (this->state_step == 5 || ((int)this->get_flag_b4()) != 0) {
            if (this->update_ground_contact() == 0U) {
                this->transition_enemy_state(9);
            } else {
                this->transition_enemy_state(4);
            }
        }
        break;
    case 0:
        switch (this->state_step) {
        case 0:
            this->advance_animation();
            if (this->motion_flags & 8) {
                this->state_step = 1;
            }
            this->update_ground_contact();
            this->check_collisions();
            break;
        case 1:
            this->advance_animation();
            if (validate_target() != 0) {
                this->enemy_copy_target_destination();
                this->update_velocity();
                angle = (s32)(10430.38043493439 * atan2_float(this->destination_direction.x, this->destination_direction.z));
            } else {
                angle = this->rotation.y;
            }
            this->rotation.y = approach_angle_limited(this->rotation.y, angle, 0x1000);
            if (this->is_passing_frame(10.0f)) {
                this->state_step = 2;
            }
            this->update_ground_contact();
            this->check_collisions();
            break;
        case 2:
            this->advance_animation();
            if (validate_target() != 0) {
                this->enemy_copy_target_destination();
                this->update_velocity();
            }
            if (this->frame + this->play_speed >= 14.0f) {
                if (this->check_body_collision_at(this->rotation.y, this->destination_distance - 20.0f) != 0) {
                    this->state_step = 5;
                } else {
                    d = this->destination_distance - 20.0f;
                    VecCopy(&v, &this->position);
                    v.x += this->destination_direction.x * d;
                    v.y += 20.0f;
                    v.z += this->destination_direction.z * d;
                    if (csnVecterUnder(&v, 0x15) != 0U) {
                        this->state_step = 3;
                        this->state_value = (this->destination_distance - 20.0f) / 12.857143f;
                        this->set_invulnerable();
                        play_sound_effect(this->remap_sound_for_area(0x4003AD11), &this->position, 0, 0);
                    } else {
                        this->state_step = 5;
                    }
                }
            }
            this->update_ground_contact();
            this->check_collisions();
            break;
        case 3:
            this->advance_animation();
            if (this->frame + this->play_speed >= 23.0f) {
                this->state_step = 4;
                this->clear_invulnerable();
                play_sound_effect(this->remap_sound_for_area(0x4003AD12), &this->position, 0, 0);
                spawn_particle_effect(&this->position, 0xF3);
            }
            this->move_with_wall_slide_commit(this->destination_direction.x, this->destination_direction.z, this->state_value);
            this->update_body_colliders();
            break;
        case 4:
            this->advance_animation();
            if (this->is_passing_frame(25.0f)) {
                if (this->enemy_check_target_valid() != 0) {
                    if (this->current_target->select_melee_contact_body(this, 1.0f) != 0) {
                        this->current_target->receive_physical_attack(this, 1.0f);
                        this->current_target->apply_knockback_from_attacker(this, 3.0f);
                    }
                }
                play_sound_effect(this->remap_sound_for_area(0x4003AD13), &this->position, 0, 0);
            }
            this->state_value *= 0.85f;
            this->move_with_wall_slide_on_ground(this->destination_direction.x, this->destination_direction.z, this->state_value);
            this->check_collisions();
            break;
        }
        if (this->state_step != 0) {
            entry = TObjEneMe3ShinowaMirage::attack_trail->lookup(this->frame);
            if (entry != NULL) {
                push_matrix();
                set_matrix_identity(0);
                post_translate_matrix(&this->position.x);
                rotate_matrix_y(0, this->rotation.y);
                matrix_mult_vec_array(NULL, entry, pts, 2);
                pop_matrix();
                this->attack_traces[0]->add_segment(&pts[0], &pts[1]);
            }
        }
        break;
    case 5:
        this->body_y = this->position.y;
        this->body_offset_y = 0.0f;
        this->clear_invulnerable();
        this->clear_active_flags();
        break;
    }
}
