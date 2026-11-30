// sonar-override: psov3 .text:0x8031786C portability
// The material's diffuse colour lies in the chunk's polygon list, which the importer puts in the host's order as
// 16-bit words (sl_ninja_chunk_list_to_host); the game keeps an s32 or u32 pointer at the colour and stores it whole.
// The console's store puts the high half first, as the chunk's words lie; on the little-endian host a 32-bit store
// puts the halves the other way round, so the chunk would hold the colour's green-blue where its alpha-red goes. The
// colour is stored as the chunk's two 16-bit words, high first. Retired when the decomp writes the colour as the
// chunk's 16-bit words (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void TObjEneMe3SinowZoa::render() {
    s32 mode;
    s32 draw;
    s32 i;

    if (check_demo_mode() != 0) {
        this->render_demo();
        return;
    }
    is_alternate_variant();
    if (this->behavior_flags & 2) {
        mode = 0;
    } else if (TObjEneDD::is_main_phase_15() != 0) {
        mode = this->classify_actor_view_detail(view_detail_near_depth, view_detail_far_depth, 15.0f);
    } else if (this->update_object_view_visibility(400.0f, 15.0f) != 0) {
        mode = 1;
    } else {
        mode = 0;
    }
    if (mode != 0) {
        if (this->render_model_if_visible() != 0) {
            return;
        }
        this->update_secondary_light();
        saved_model_render_flags = model_render_flags;
        saved_chunk_polygon_flags_and_mask = chunk_polygon_flags_and_mask;
        saved_chunk_polygon_flags_or_mask = chunk_polygon_flags_or_mask;
        copy_argb(&saved_model_draw_color, &model_material_color);
        if (!(this->floor_flags & 0x4000)) {
            this->update_player_state_default();
            TObjEneDD::clear_global_flag_400();
        }
        toggle_particle_effect();
        set_texture_list(this->texlist);
        for (i = 0; i < 3; i++) {
            if (me3_sinow_zoa_material_color_pointers[i] != NULL) {
                ((u16 *)me3_sinow_zoa_material_color_pointers[i])[0] = (u16)((u32)(this->material_color) >> 16);
                ((u16 *)me3_sinow_zoa_material_color_pointers[i])[1] = (u16)(this->material_color);
            }
        }
        draw = 1;
        if (this->try_run_effect_m6() != 0) {
            if (defer_render() != 0) {
                draw = 0;
            } else if (this->stealthed != 0) {
                draw = 0;
            }
        } else if (this->fade.has_partial_opacity() != 0) {
            this->fade.set_flags_and_apply_damage_color();
            if (defer_render() != 0) {
                draw = 0;
            }
        } else if (this->stealthed != 0) {
            draw = 0;
        }
        if (draw != 0) {
            push_matrix();
            post_translate_matrix(&this->position.x);
            translate_matrix(0, 0.0f, this->body_offset_y, 0.0f);
            rotate_matrix_y(0, this->rotation.y);
            me3_sinow_zoa_render_node_index = 0;
            if (mode == 1) {
                this->draw();
            } else {
                this->draw_motion_model();
            }
            pop_matrix();
        }
        if (this->try_run_effect_m7() == 0 && this->fade.has_partial_opacity() != 0) {
            this->fade.clear_flag_and_notify();
        }
        copy_argb(&model_material_color, &saved_model_draw_color);
        chunk_polygon_flags_and_mask = saved_chunk_polygon_flags_and_mask;
        chunk_polygon_flags_or_mask = saved_chunk_polygon_flags_or_mask;
        model_render_flags = saved_model_render_flags;
        this->update_primary_light();
    }
    end_effect_render();
}
