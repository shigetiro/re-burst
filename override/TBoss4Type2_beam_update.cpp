// sonar-override: psov3 .text:0x80055F5C portability
// Dark Falz's technique levels and its hit power are battle movement parameter 0x36's integer words 0, 1 and 2,
// read through TBoss4Type2Params, which types the two levels saddr: eight bytes each on the host, so the view's
// levels and power lie at other words of the record than the console's (a level would take two of its words as
// one). They are read as the record's own integer words, values.integers[0] to [2]. Retired when the decomp types
// the levels s32 (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void TBoss4Type2::beam_update() {
    s32 idx = action - 6;
    Vec v = node_positions[idx];
    Vec p;
    s32 a;
    s32 b;
    TParticleCtrl *effect;
    f32 t;
    if (action_timer == 0x4B) {
        set_attack_pattern_by_index(boss4_type2_attack_pattern_table[idx]);
    }
    if (anim == 6 || anim == 7) {
        t = anim_frame;
        if (t > 17.0f) {
            if (parts[2] != 0) {
                TParticleCtrl::release(parts[2]);
                parts[2] = 0;
            }
        } else if (t >= 8.0f && parts[2] == 0) {
            if ((parts[2] = create_particle_emitter(&v, 0xF7)) != 0) {
                parts[2]->set_flags(0x40);
            }
        }
        if (anim_frame >= 8.0f && anim_frame <= 17.0f) {
            play_persistent_sound(0x4003B512, this, &position, 0, 1);
        }
    }
    if (action_timer == 0x26) {
        effect = spawn_particle_effect(&v, 0xFD);
        if (effect != 0) {
            effect->set_flags(0x40);
        }
        play_sound_effect(0x4003A813, &position, 0, 1);
        start_pad_rumble_all(0xC0, 0xF);
    }
    if (action_timer <= 0x26 && action_timer >= 4 && !(action_timer & 1)) {
        VecCopy(&p, &beam_pos);
        p.x += 20.0f * beam_side.x;
        p.z += 20.0f * beam_side.z;
        if (idx == 0) {
            TTecRaBarta::create(this, &p, &p, dispatch_shared_handler_a(0x36)->values.integers[1]);
        } else {
            const BattleMovementParams *params = dispatch_shared_handler_a(0x36);
            TTecRaFoie::create(this, &p, &p, params->values.integers[0]);
        }
        add_radar_scaled_marker(&p, -0x5DB4, 1, 1, 2.5f);
        beam_side.x *= -1.0f;
        beam_side.z *= -1.0f;
        if (vector_length(&beam_pos) > 280.0f) {
            normalize_vector(&beam_pos);
            beam_pos.x *= 280.0f;
            beam_pos.z *= 280.0f;
            a = (s32)((10430.38043493439) * atan2_float(beam_pos.x, beam_pos.z));
            b = (s32)((10430.38043493439) * atan2_float(beam_dir.x, beam_dir.z));
            b += angle_diff_s16(b, a);
            beam_dir.x = -sin_table_lookup(b);
            beam_dir.z = -cos_table_lookup(b);
        }
        beam_pos.x = 50.0f * beam_dir.x + beam_pos.x;
        beam_pos.z = 50.0f * beam_dir.z + beam_pos.z;
    }
    if (action_timer > 0x87) {
        beam_ratio = (f32)(0x96 - action_timer) / 15.0f;
    } else if (action_timer >= 0x11) {
        beam_ratio = 1.0f;
    } else if (action_timer > 2) {
        beam_ratio = (f32)(action_timer - 2) / 15.0f;
    } else {
        beam_ratio = 0.0f;
    }
    update_orbit_position();
    if (--action_timer < 0) {
        if (game_difficulty_selection == 3) {
            spawn_bishi_around_players();
        }
        change_action(stop_action);
    }
}
