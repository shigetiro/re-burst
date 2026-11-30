// sonar-override: psov3 .text:0x800A5154 portability
// TObjEneSaver's nail state, as the game's own, with its two trail points in one array. The original transforms the
// sampled pair into v with matrix_mult_vec_array(NULL, entry, &v, 2), which writes two Vecs from v's address, and
// passes w as the second point: the console's frame held v at 8(r1) and w at 20(r1), right after it, so the second
// write landed in w. A host compiler lays the locals out its own way: GCC's stack protector stopped the port at a
// Booma's claw trail in Forest 1 ("stack smashing detected"), the same write as here. Here the pair is one array, the
// console's layout made explicit. Retired by the decompilation declaring the two points as one Vec array, as
// TObjEneMoja's and TObjEneBm9Mericarol's trails already are, once that still matches.
void TObjEneSaver::state_nail() {
    Vec pts[2];
    u16 id;

    id = targetId;
    if (id < 0x1000) {
        TObjPlayer *p = get_player_by_client_id(id);
        if (p != NULL && p->get_floor() == get_current_floor()) {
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
    bodies->flags |= 1;
    actorFlags &= 0xF9FBFFFF;
    advance_animation();
    step_angle_clamped(0);
    switch (phase) {
    case 0:
        phase = 1;
        apply_actor_gravity(this, NULL, 0.0f);
        play_sound_effect(remap_sound_for_area(0x4003AD02), &position, 0, 0);
        break;
    case 1:
        if (!(actorFlags & 0x800000)) {
            apply_actor_gravity(this, NULL, 0.0f);
        }
        if (is_passing_frame(7.0f)) {
            if (target != NULL && target->select_melee_contact_body(this, 1.0f) != 0) {
                f32 damage = target->receive_physical_attack(this, 1.0f);
                target->apply_knockback_from_attacker(this, damage);
                guard_hp = guard_hp + damage;
                particle_type = 0x10E;
                if (guard_hp_max < guard_hp) {
                    guard_hp = guard_hp_max;
                }
                play_sound_effect(remap_sound_for_area(0x4003B241), &body_center, 0, 0);
            }
        }
        if (0.0f <= frame && frame <= 7.0f) {
            Vec *entry = saver_nail_trail_points->lookup(frame);
            if (entry != NULL) {
                push_matrix();
                set_matrix_identity(0);
                post_translate_matrix(&position.x);
                rotate_matrix_y(0, rotation.y);
                matrix_mult_vec_array(NULL, entry, pts, 2);
                pop_matrix();
                if (attack_traces[2] != NULL) {
                    attack_traces[2]->add_segment(&pts[0], &pts[1]);
                }
            }
        }
        if (action_flags != 4) {
            phase = 2;
            step_counter++;
        }
        break;
    case 2:
        calc_move_state();
        if (step_counter >= 2) {
            step_counter = 0;
            state_flags &= ~8;
        }
        actorFlags &= ~0x200000;
        break;
    }
    check_object_collisions();
    check_enemy_body_collisions(this);
    minimap_render_dot(&position, -0x5DB4, 1, 0);
    submit_cursor_candidate(this, -1);
}
