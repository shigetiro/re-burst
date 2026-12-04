// sonar-override: psov3 .text:0x80045EEC portability
// The material's colour lies in the chunk's polygon list, which the importer puts in the host's order as 16-bit
// words (sl_ninja_chunk_list_to_host); the game keeps a byte pointer at the list and writes the colour's bytes at the
// console's offsets. On the little-endian host each 16-bit word's bytes lie the other way round, so those writes
// would land on the other byte of the word. Each byte is set by the word's value,
// the console's byte k being word k / 2's high byte when k is even. Retired when the decomp writes the colour by
// the chunk's 16-bit words (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void TBoss3VoloptP02::update_pillar_heal_state() {
    // Sets the console's byte k of the chunk's 16-bit words by the word's value: the high byte when k is even.
    auto set_chunk_byte = [](u8 *words, s32 k, u8 v) {
        u16 *w = (u16 *)words + k / 2;
        *w = (k & 1) != 0 ? (u16)((*w & 0xFF00) | v) : (u16)((*w & 0x00FF) | (v << 8));
    };
    if (behavior_flags & 0x40000) {
        next_action = 0;
    }
    switch ((s32)state) {
    case 0:
        this->requested_action = 5;
        state = 1;
        push_players_out_of_radius();
        play_sound_effect(0x4003A817, &position, 0, 0);
        break;
    case 1: {
        f32 f;
        f32 t;
        advance_animation();
        if (is_passing_frame(20.0f)) {
            play_sound_effect(0x4003A80B, &position, 0, 0);
        }
        t = 0.083333336f * (this->frame - 18.0f);
        f = min_f32(max_f32(t, 0.0f), 1.0f);
        set_chunk_byte(node_27_color, 7, (s8)(255.0f * f));
        if (this->frame >= 38.0f) {
            Vec out;
            push_matrix_from(identity_matrix);
            Vec v = {-38.0f, 31.0f, 0.0f};
            rotate_matrix_y(0, rotation.y);
            matrix_mult_vec(0, &v, &out);
            vec3_add_to(&out, &position);
            pop_matrix();
            heal_emitter = (TObject *)create_particle_emitter(&out, 417);
            timer = 30;
            state = 2;
        }
        break;
    }
    case 2: {
        play_sound_effect(0x4003A819, &position, 0, 0);
        if (--timer <= 0) {
            s32 n;
            if (heal_emitter != NULL) {
                heal_emitter->queue_destruction();
                heal_emitter = NULL;
            }
            n = TBoss3VoloptP02::get_int_param(3) / 5;
            create_boss_health_font(&body_center, (s32)(0xFF00FF00), 30, "HP", n);
            hp = min_s32(hp + n, hpmax);
            for (s32 i = 0; i < ARRAY_COUNT(part_hp); i++) {
                if (part_hp[i] > 0) {
                    s32 v = part_hp[i] + n;
                    s32 lim = part_hp_max[i];
                    if (v < lim) {
                        lim = v;
                    }
                    part_hp[i] = lim;
                }
            }
            timer = 60;
            hp = min_s32(hp + 10, hpmax);
            heal_emitter = (TObject *)create_particle_emitter(&position, 418);
            state = 3;
            play_sound_effect(0x4002AB0E, &position, 0, 0);
        }
        break;
    }
    case 3: {
        if (--timer <= 0) {
            if (heal_emitter != NULL) {
                heal_emitter->queue_destruction();
                heal_emitter = NULL;
            }
            state = 4;
            play_sound_effect(0x4003A817, &position, 0, 0);
        }
        break;
    }
    case 4:
        advance_animation();
        if (this->action_flags != 4U) {
            run_idle_action();
        }
        break;
    case -1:
        if (heal_emitter != NULL) {
            heal_emitter->queue_destruction();
            heal_emitter = NULL;
        }
        break;
    }
}
