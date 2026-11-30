// sonar-override: psov3 .text:0x800F18C8 portability
// The material's diffuse colour lies in the chunk's polygon list, which the importer puts in the host's order as
// 16-bit words (sl_ninja_chunk_list_to_host); the game keeps an s32 or u32 pointer at the colour and stores it whole.
// The console's store puts the high half first, as the chunk's words lie; on the little-endian host a 32-bit store
// puts the halves the other way round, so the chunk would hold the colour's green-blue where its alpha-red goes. The
// colour is stored as the chunk's two 16-bit words, high first. Retired when the decomp writes the colour as the
// chunk's 16-bit words (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void TObjEneMe3Stelth::draw_with_debug_info() {
    s32 save[3];
    s32 flag;
    NJS_MOTION *motion;
    f32 frame;
    if (get_target_info() != 0) {
        if (starts_stealthed() != 0) {
            debug_printf_at(pack_debug_text_position(0, 2), stelth_debug_stelth_enable);
        } else {
            debug_printf_at(pack_debug_text_position(0, 2), stelth_debug_stelth_disable);
        }
        if (is_angle_in_range() != 0) {
            debug_printf_at(pack_debug_text_position(0xF, 2), stelth_debug_appear_ground);
        } else {
            debug_printf_at(pack_debug_text_position(0xF, 2), stelth_debug_appear_roof);
        }
        queue_debug_text(pack_debug_text_position(0, 4), (char *)stelth_debug_tecniq_attack);
        queue_debug_text(pack_debug_text_position(0, 3), (char *)stelth_debug_stelth_on);
        queue_debug_text(pack_debug_text_position(0, 6), (char *)stelth_debug_stelth_off);
        queue_debug_text(pack_debug_text_position(0, 5), (char *)stelth_debug_warp);
        if (is_alternate_variant() != 0) {
            debug_printf_at(pack_debug_text_position(0, 9), stelth_debug_tex_spigell);
        } else {
            debug_printf_at(pack_debug_text_position(0, 9), stelth_debug_tex_berill);
        }
    }
    flag = is_alternate_variant();
    if (update_object_view_visibility(400.0f, 15.0f) != 0) {
        set_texture_list(texlist);
        toggle_particle_effect();
        if (flag != 0) {
            NJS_TEXNAME *textures = texlist->textures;
            s32 i;
            for (i = 0; i < 3; i++) {
                save[i] = textures[i].texaddr;
            }
            for (i = 0; i < 3; i++) {
                textures[i].texaddr = textures[i + 3].texaddr;
            }
        }
        push_matrix();
        post_translate_matrix((f32 *)&position);
        rotate_matrix_y(0, rotation.y);
        scale_matrix(0, 1.0f, 1.0f, 1.0f);
        {
            s32 i;
            for (i = 0; i < 3; i++) {
                if (me3_stelth_material_color_pointers[i] != NULL) {
                    ((u16 *)me3_stelth_material_color_pointers[i])[0] = (u16)((u32)(0xB000FFB0) >> 16);
                    ((u16 *)me3_stelth_material_color_pointers[i])[1] = (u16)(0xB000FFB0);
                }
            }
        }
        if (mode == 0) {
            s32 idx = requested_action;
            if (idx < 0) {
                idx = 0;
            } else if (idx >= 0xD) {
                idx = 0xC;
            }
            motion = (NJS_MOTION *)motion_list[action_table[idx].motion].motion;
            frame = parameters[3];
            if (frame < 0.0f) {
                frame = 0.0f;
            } else if (frame > (motion->nbFrame - 1)) {
                frame = (motion->nbFrame - 1);
            }
            set_ginja_draw_list_mask(3);
            set_motion_packed_rotation();
            draw_ginja_model_with_motion(model, motion, frame);
            clear_motion_packed_rotation();
            set_ginja_draw_list_mask(1);
            current_motion = motion;
            this->frame = frame;
            frame = get_node_world_y();
            print_float_padded(pack_debug_text_position(0, 7), 5, frame);
        } else {
            model_render_flags &= ~0x400;
        }
        pop_matrix();
        if (flag != 0) {
            s32 i;
            NJS_TEXNAME *textures = texlist->textures;
            for (i = 0; i < 3; i++) {
                textures[i].texaddr = save[i];
            }
        }
        end_effect_render();
    }
}
