// sonar-override: psov3 .text:0x800F1CD4 portability
// The material's diffuse colour lies in the chunk's polygon list, which the importer puts in the host's order as
// 16-bit words (sl_ninja_chunk_list_to_host); the game keeps an s32 or u32 pointer at the colour and stores it whole.
// The console's store puts the high half first, as the chunk's words lie; on the little-endian host a 32-bit store
// puts the halves the other way round, so the chunk would hold the colour's green-blue where its alpha-red goes. The
// colour is stored as the chunk's two 16-bit words, high first. Retired when the decomp writes the colour as the
// chunk's 16-bit words (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void TObjEneMe3Stelth::render() {
    s32 mode;
    s32 draw;
    if (check_demo_mode()) {
        draw_with_debug_info();
        return;
    }
    is_alternate_variant();
    if (behavior_flags & 2) {
        mode = 0;
    } else if (is_online()) {
        mode = classify_actor_view_detail(view_detail_near_depth, view_detail_far_depth, 15.0f);
    } else if (update_object_view_visibility(400.0f, 15.0f) != 0) {
        mode = 1;
    } else {
        mode = 0;
    }
    if (stealthed != 0 && !is_split_screen() && TDeferredRenderQueue::enqueue_in_instance(this) != 0) {
        return;
    }
    if (mode != 0) {
        update_player_state_default();
        update_secondary_light();
        saved_model_render_flags = model_render_flags;
        TObjEneDD::enable_model_depth_write();
        toggle_particle_effect();
        saved_chunk_polygon_flags_and_mask = chunk_polygon_flags_and_mask;
        saved_chunk_polygon_flags_or_mask = chunk_polygon_flags_or_mask;
        copy_argb(&saved_model_draw_color, &model_material_color);
        if (is_split_screen()) {
            s32 i;
            for (i = 0; i < 3; i++) {
                if (me3_stelth_material_color_pointers[i] != 0) {
                    ((u16 *)me3_stelth_material_color_pointers[i])[0] = (u16)((u32)(material_color) >> 16);
                    ((u16 *)me3_stelth_material_color_pointers[i])[1] = (u16)(material_color);
                }
            }
            draw = 1;
            if (stealthed != 0) {
                if (behavior_flags & 8) {
                    fade.set_flags_and_apply_damage_color();
                } else {
                    model_render_flags |= 0x820;
                    NJS_ARGB c = stelth_render_color_a;
                    set_constant_material(&c);
                    set_chunk_material_override_pair(NJD_FST_MASK, NJD_FST_UA);
                }
                if (defer_render() != 0) {
                    draw = 0;
                }
            } else if (apply_fade_if_flag_4() != 0) {
                if (defer_render() != 0) {
                    draw = 0;
                }
            } else {
                model_render_flags |= 0x820;
                NJS_ARGB c = stelth_render_color_b;
                set_constant_material(&c);
                set_chunk_material_override_pair(NJD_FST_MASK, NJD_FST_UA);
            }
            if (draw != 0) {
                set_texture_list(texlist);
                push_matrix();
                post_translate_matrix(&position.x);
                translate_matrix(0, 0.0f, body_offset_y, 0.0f);
                rotate_matrix_y(0, rotation.y);
                me3_stelth_render_node_index = 0;
                if (mode == 1) {
                    TObjMotion::draw();
                } else {
                    draw_motion_model();
                }
                pop_matrix();
            }
            if (stealthed != 0) {
                if (behavior_flags & 8) {
                    fade.clear_flag_and_notify();
                }
            } else {
                clear_fade_if_flag_4();
            }
        } else {
            s32 i;
            if (stealthed != 0) {
                begin_effect_render();
                if (behavior_flags & 8) {
                    setup_capture_blend_tev();
                    model_render_flags |= 0x8021;
                    NJS_ARGB c = me3_stelth_render_color;
                    set_constant_material(&c);
                    set_color_blend_mode(1, 4, 5, 0);
                } else {
                    setup_particle_tev(0);
                }
            } else {
                model_render_flags |= 0x8021;
                NJS_ARGB c = me3_stelth_secondary_render_color;
                set_constant_material(&c);
                set_color_blend_mode(1, 4, 5, 0);
            }
            set_texture_list(texlist);
            for (i = 0; i < 3; i++) {
                if (me3_stelth_material_color_pointers[i] != 0) {
                    ((u16 *)me3_stelth_material_color_pointers[i])[0] = (u16)((u32)(material_color) >> 16);
                    ((u16 *)me3_stelth_material_color_pointers[i])[1] = (u16)(material_color);
                }
            }
            apply_fade_if_flag_4();
            push_matrix();
            post_translate_matrix(&position.x);
            translate_matrix(0, 0.0f, body_offset_y, 0.0f);
            rotate_matrix_y(0, rotation.y);
            me3_stelth_render_node_index = 0;
            projection_scroll += 0x222;
            stelth_projection_texture_handle = projection_scroll;
            set_model_node_callback(TObjEneMe3Stelth::add_instance);
            if (stealthed != 0) {
                set_ginja_draw_list_mask(3);
            }
            if (mode == 1) {
                draw_ginja_motion_model();
            } else {
                draw_model();
            }
            if (stealthed != 0) {
                set_ginja_draw_list_mask(2);
            }
            set_model_node_callback(0);
            pop_matrix();
            clear_fade_if_flag_4();
            if (stealthed != 0) {
                reset_particle_tev();
            }
        }
        copy_argb(&model_material_color, &saved_model_draw_color);
        chunk_polygon_flags_and_mask = saved_chunk_polygon_flags_and_mask;
        chunk_polygon_flags_or_mask = saved_chunk_polygon_flags_or_mask;
        end_effect_render();
        model_render_flags = saved_model_render_flags;
        update_primary_light();
    }
    end_effect_render();
}
