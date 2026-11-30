// sonar-override: psov3 .text:0x80043B48 portability
// The material's colour lies in the chunk's polygon list, which the importer puts in the host's order as 16-bit
// words (sl_ninja_chunk_list_to_host); the game keeps a byte pointer at the list and writes the colour's bytes at the
// console's offsets. On the little-endian host each 16-bit word's bytes lie the other way round, so those writes
// would land on the other byte of the word. Each byte is set by the word's value,
// the console's byte k being word k / 2's high byte when k is even. Retired when the decomp writes the colour by
// the chunk's 16-bit words (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void TBoss3VoloptP01::render() {
    // Sets the console's byte k of the chunk's 16-bit words by the word's value: the high byte when k is even.
    auto set_chunk_byte = [](u8 *words, s32 k, u8 v) {
        u16 *w = (u16 *)words + k / 2;
        *w = (k & 1) != 0 ? (u16)((*w & 0xFF00) | v) : (u16)((*w & 0x00FF) | (v << 8));
    };
    u32 flags;

    if (!(actorFlags & 0x02000000) && update_object_view_visibility(400.0f, 40.0f) != 0) {
        set_texture_list(texlist);
        select_actor_lighting(this);
        toggle_particle_effect();
        push_matrix();
        if (check_demo_mode() == 1) {
            post_translate_matrix(&position.x);
            rotate_matrix_y(0, rotation.y);
            draw_chunk_object(model);
        } else {
            translate_matrix(0, position.x, position.y + y_offset, position.z);
            rotate_matrix_y(0, rotation.y);
            flags = behavior_flags;
            if (flags & 0x40000) {
                draw_chunk_model(model->child->model);
            } else {
                if (flags & 0x80000) {
                    set_chunk_byte(volopt_p01_breakup_color_ptr, 7, 255.0f * fabs_float(sin_table_lookup(pulse_angle)));
                    set_chunk_byte(volopt_p01_breakup_color_ptr, 4, 0);
                    set_chunk_byte(volopt_p01_breakup_color_ptr, 5, 0);
                } else {
                    set_chunk_byte(volopt_p01_breakup_color_ptr, 7, 0);
                    set_chunk_byte(volopt_p01_breakup_color_ptr, 4, 0xCC);
                    set_chunk_byte(volopt_p01_breakup_color_ptr, 5, 0xFF);
                }
                draw();
            }
        }
        pop_matrix();
        restore_scene_lighting();
        end_effect_render();
    }
}
