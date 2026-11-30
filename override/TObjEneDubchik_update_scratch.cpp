// sonar-override: psov3 .text:0x800A93E4 portability
// TObjEneDubchik's scratch, as the game's own, with each of its two trail point pairs in one array. The original
// transforms each sampled pair with matrix_mult_vec_array(NULL, h, &a, 2), which writes two Vecs from a's address, and
// passes b as the pair's second point: the console's frame held a1 at 16(r1) with b1 at 28(r1), and a2 at 40(r1) with
// b2 at 52(r1), so each second write landed in its b. A host compiler lays the locals out its own way: GCC's stack
// protector stopped the port at a Booma's claw trail in Forest 1 ("stack smashing detected"), the same write as here.
// Here each pair is one array, the console's layout made explicit. Retired by the decompilation declaring each pair as
// one Vec array, as TObjEneMoja's and TObjEneBm9Mericarol's trails already are, once that still matches.
void TObjEneDubchik::update_scratch() {
    s32 act;
    Vec *h0;
    Vec *h1;
    Vec pts2[2];
    Vec pts1[2];

    switch ((s32)state) {
    case 0: {
        s16 a = 2;
        if (collapsed != 0) {
            a = 12;
        }
        requested_action = a;
        actorFlags |= 0x200000;
        saver->clear_segments();
        state = 1;
    }
    case 1:
        if (target != NULL) {
            VecCopy(&move_destination, &target->body_center);
            enemy_turn_toward_dest(movementParameters->turn_speed);
        }
        advance_animation();
        act = -1;
        if (is_passing_frame(dubchik_scratch_hit_frames[collapsed])) {
            if (parts[2] == NULL) {
                act = 4;
            }
        } else if (is_passing_frame(dubchik_scratch_hit_frames[collapsed + 2]) && parts[1] == NULL) {
            act = 3;
        }
        if (act >= 0) {
            play_sound_effect(remap_sound_for_area(0x4003AD03), &position, 0, 0);
            if (target != NULL && target->select_melee_contact_body(this, 1.0f) != 0) {
                target->receive_physical_attack(this, 1.0f);
                target->apply_knockback_from_attacker(this, 3.0f);
                if (variant != 0 && random_ratio() <= 0.16666667f) {
                    DirectAttackPayload p = {0x11, 0};
                    target->receive_direct_attack(this, p, 0, -1, -1);
                }
            }
        }
        check_object_collisions();
        check_enemy_body_collisions(this);
        h0 = dubchik_scratch_trail0_points[collapsed]->lookup((f32)frame);
        h1 = dubchik_scratch_trail1_points[collapsed]->lookup((f32)frame);
        push_matrix();
        set_matrix_identity(0);
        post_translate_matrix(&position.x);
        rotate_matrix_y(0, rotation.y);
        if (h0 != 0) {
            matrix_mult_vec_array(NULL, h0, pts1, 2);
            saver->add_segment(&pts1[0], &pts1[1]);
        }
        if (h1 != 0) {
            saddr start = (saddr)pts2;
            matrix_mult_vec_array(NULL, h1, (Vec *)start, 2);
            saver->add_segment((Vec *)start, &pts2[1]);
        }
        pop_matrix();
        if (action_flags != 4) {
            update_if_active(1);
            state = -1;
        }
        break;
    case -1:
        actorFlags &= ~0x200000;
        break;
    }
}
