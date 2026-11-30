// sonar-override: psov3 .text:0x800477A0 portability
// The material's colour lies in the chunk's polygon list, which the importer puts in the host's order as 16-bit
// words (sl_ninja_chunk_list_to_host); the game keeps a byte pointer at the list and writes the colour's bytes at the
// console's offsets. On the little-endian host each 16-bit word's bytes lie the other way round, so those writes
// would land on the other byte of the word. Each byte is set by the word's value,
// the console's byte k being word k / 2's high byte when k is even. Retired when the decomp writes the colour by
// the chunk's 16-bit words (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void TBoss3VoloptP02::run_task() {
    // Sets the console's byte k of the chunk's 16-bit words by the word's value: the high byte when k is even.
    auto set_chunk_byte = [](u8 *words, s32 k, u8 v) {
        u16 *w = (u16 *)words + k / 2;
        *w = (k & 1) != 0 ? (u16)((*w & 0xFF00) | v) : (u16)((*w & 0x00FF) | (v << 8));
    };
    f32 wave;
    s32 previous;
    wave = sin_table_lookup(pulse_angle);
    set_chunk_byte(node_44_color, 6, (s8)fabs_float(wave * pulse_color[0]));
    set_chunk_byte(node_44_color, 5, (s8)fabs_float(wave * pulse_color[1]));
    set_chunk_byte(node_44_color, 4, (s8)fabs_float(wave * pulse_color[2]));
    pulse_angle += pulse_speed;
    if (check_demo_mode() != 1) {
        if (is_actor_dead() != 0) {
            run_death_reaction();
        } else if (test_flag30_512() != 0) {
            if (TBoss3Volopt::is_v2_mode() != 0) {
                distribute_part_damage();
                actorFlags &= ~0x200;
                position.y = 0.0f;
            } else {
                run_hit_reaction();
            }
        }
        if (test_actor_flags(0x4000) != 0) {
            if (this->add_status_effect_timer(4, -1) <= 0) {
                status_effects[4].clear();
                clear_actor_flags(0x4000);
            }
        } else {
            if (mode != next_action) {
                previous = state;
                if (previous != -1) {
                    saved_state = previous;
                    state = -1;
                    run_state();
                }
                previous_action = mode;
                mode = next_action;
                state = 0;
            }
            run_state();
            update_prev_position();
            copy_position();
            submit_cursor_candidate(this, -1);
            minimap_render_dot(&position, -0x5DB4, 1, 0);
            fade.update();
            clear_all_status_effects();
        }
    }
}
