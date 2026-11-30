// sonar-override: psov3 .text:0x800BDD70 portability
// TObjGrass's swing attack, as the game's own, with its two trail points in one array. The original transforms the
// sampled pair into trace_base with matrix_mult_vec_array(NULL, ent, &trace_base, 2), which writes two Vecs from
// trace_base's address, and passes trace_tip as the second point: the console's frame held trace_base at 20(r1) and
// trace_tip at 32(r1), right after it, so the second write landed in trace_tip. A host compiler lays the locals out its
// own way: GCC's stack protector stopped the port at a Booma's claw trail in Forest 1 ("stack smashing detected"), the
// same write as here. Here the pair is one array, the console's layout made explicit. Retired by the decompilation
// declaring the two points as one Vec array, as TObjEneMoja's and TObjEneBm9Mericarol's trails already are, once that
// still matches.
void TObjGrass::update_swing_attack() {
    Vec pts[2];
    Vec to_target;
    s32 ang;
    Vec *ent;
    s32 idx;
    clear_actor_flags(0x04040000);
    advance_animation();
    switch (this->phase) {
    default:
        this->phase = 0;
    case 0:
        if (this->target == NULL) {
            this->actorFlags &= ~0x200000;
            this->timer = 0;
        } else {
            VecCopy(&to_target, &this->target->body_center);
            subtract_vector(&to_target, &this->body_center);
            ang = turn_toward_direction(this->movementParameters->turn_speed, &to_target);
            apply_actor_gravity(this, (s32 *)(0), (0.0f));
            if (ang < this->attack_params->get_attack_angle()) {
                this->phase = 1;
                if ((0.5f) < random_ratio()) {
                    this->requested_action = 2;
                } else {
                    this->requested_action = 3;
                }
            }
        }
        break;
    case 1:
        apply_actor_gravity(this, (s32 *)(0), (0.0f));
        if (is_passing_frame((f32)(14.0f))) {
            if (this->target != NULL && this->target->select_melee_contact_body(this, (1.0f)) != 0) {
                f32 damage = this->target->receive_physical_attack(this, (1.0f));
                this->target->apply_knockback_from_attacker(this, damage);
            }
            switch (get_current_floor_area()) {
            case AREA_CAVE1:
            case AREA_CAVE2:
            case AREA_CAVE3:
                play_sound_effect(0x4003A60D, &this->position, 0, 0);
                break;
            case AREA_BATTLE1:
            case AREA_BATTLE2:
                if (enable_v2_features == 1) {
                    play_sound_effect(0x30022, &this->position, 0, 0);
                }
                break;
            case AREA_PIONEER2_EP2:
                break;
            case AREA_VR_TEMPLE_ALPHA:
            case AREA_VR_TEMPLE_BETA:
                play_sound_effect(0x3A316, &this->position, 0, 0);
                break;
            }
        }
        if (this->frame < (2e+01f)) {
            switch (this->requested_action) {
            case 2:
                ent = grass_left_attack_points->lookup(this->frame);
                idx = 0;
                break;
            case 3:
                ent = grass_right_attack_points->lookup(this->frame);
                idx = 1;
                break;
            default:
                ent = NULL;
                break;
            }
            if (ent != NULL) {
                push_matrix();
                set_matrix_identity(0);
                post_translate_matrix(&this->position.x);
                rotate_matrix_y(0, this->rotation.y);
                scale_matrix(0, (1.3f), (1.3f), (1.3f));
                matrix_mult_vec_array(NULL, ent, pts, 2);
                pop_matrix();
                if (this->savers[idx] != NULL) {
                    this->savers[idx]->add_segment(&pts[0], &pts[1]);
                }
            }
        }
        if (this->action_flags != 4U) {
            this->phase = 2;
            this->requested_action = 0;
            this->timer = 0xF;
        }
        break;
    case 2:
        apply_actor_gravity(this, (s32 *)(0), (0.0f));
        (this->timer)--;
        if (this->timer < 0) {
            this->actorFlags &= ~0x200000;
            this->timer = 0;
        }
        break;
    }
    update_collisions();
    play_persistent_sound(remap_sound_for_area(0x4003A801), this, &this->position, 0, 0);
    play_effect_if_v2(-0x200);
    minimap_render_dot(&this->position, -0x5DB4, 1, 0);
}
