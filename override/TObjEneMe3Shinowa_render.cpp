// sonar-override: psov3 .text:0x800E4B40 portability
// The material's diffuse colour lies in the chunk's polygon list, which the importer puts in the host's order as
// 16-bit words (sl_ninja_chunk_list_to_host); the game keeps an s32 or u32 pointer at the colour and stores it whole.
// The console's store puts the high half first, as the chunk's words lie; on the little-endian host a 32-bit store
// puts the halves the other way round, so the chunk would hold the colour's green-blue where its alpha-red goes. The
// colour is stored as the chunk's two 16-bit words, high first. Retired when the decomp writes the colour as the
// chunk's 16-bit words (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void TObjEneMe3Shinowa::render() {
    s32 detail;
    s32 draw;
    s32 i;
    if (check_demo_mode() != 0) {
        render_demo();
        return;
    }
    is_gold_enabled();
    if (behavior_flags & 2) {
        detail = 0;
    } else if (TObjEneDD::is_main_phase_15() != 0) {
        detail = classify_actor_view_detail(view_detail_near_depth, view_detail_far_depth, 15.0f);
    } else if (update_object_view_visibility(400.0f, 15.0f) != 0) {
        detail = 1;
    } else {
        detail = 0;
    }
    if (detail != 0) {
        update_player_state_default();
        set_texture_list(texlist);
        update_secondary_light();
        saved_model_render_flags = model_render_flags;
        TObjEneDD::clear_global_flag_400();
        toggle_particle_effect();
        for (i = 0; i < 3; i++) {
            if (TObjEneMe3ShinowaMirage::material_color_pointers[i] != NULL) {
                ((u16 *)TObjEneMe3ShinowaMirage::material_color_pointers[i])[0] = (u16)((u32)(material_color) >> 16);
                ((u16 *)TObjEneMe3ShinowaMirage::material_color_pointers[i])[1] = (u16)(material_color);
            }
        }
        draw = 1;
        if ((update_effect() != 0) && (defer_render() != 0)) {
            draw = 0;
        }
        if (draw != 0) {
            push_matrix();
            post_translate_matrix(&position.x);
            translate_matrix(0, 0.0f, body_offset_y, 0.0f);
            rotate_matrix_y(0, rotation.y);
            TObjEneMe3ShinowaMirage::render_node_index = 0;
            set_chunk_model_node_callback(TObjEneMe3ShinowaMirage::advance_camera_ctrl_step);
            if (detail == 1) {
                TObjMotion::draw();
            } else {
                draw_motion_model();
            }
            set_chunk_model_node_callback(NULL);
            pop_matrix();
        }
        dispatch_if_active();
        model_render_flags = saved_model_render_flags;
        update_primary_light();
        VecCopy(&body_center, &TObjEneMe3ShinowaMirage::body_node_position);
    } else if ((get_main_phase() == 0xF) || (is_split_screen() == 0)) {
        VecCopy(&body_center, &position);
    }
    end_effect_render();
}
