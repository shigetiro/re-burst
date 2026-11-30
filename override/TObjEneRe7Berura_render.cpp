// sonar-override: psov3 .text:0x80092CCC portability
// The material's diffuse colour lies in the chunk's polygon list, which the importer puts in the host's order as
// 16-bit words (sl_ninja_chunk_list_to_host); the game keeps an s32 pointer at node 2's colour and stores it whole.
// The console's store puts the high half first, as the chunk's words lie; on the little-endian host a 32-bit store
// puts the halves the other way round. Node 2's colour is stored as the chunk's two 16-bit words, high first; node
// 1's the game already writes as 16-bit words, low half first, as the console does. Retired when the decomp writes
// node 2's colour as the chunk's 16-bit words (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void TObjEneRe7Berura::render() {
    RenderFadeState *fade;
    s32 visible;
    s32 cam;
    s32 i;
    s32 draw_arms;
    s32 draw_body;
    s32 arm;
    s32 hand;
    if (check_demo_mode() != 0) {
        render_demo();
        return;
    }
    cam = 0;
    if (is_split_screen() != 0) {
        cam = TCameraCtrl::get_camera_mode();
    }
    if (status_flags & 1) {
        visible = 0;
    } else if (TObjEneDD::is_main_phase_15() != 0) {
        visible = classify_actor_view_detail(view_detail_near_depth, view_detail_far_depth, 15.0f);
    } else if (update_object_view_visibility(400.0f, 15.0f) != 0) {
        visible = 1;
    } else {
        visible = 0;
    }
    if (visible != 0) {
        if (mode != 0xB) {
            Vec v = berura_shadow_scale;
            draw_ground_shadow(&v, 0);
        }
        update_secondary_light();
        saved_model_render_flags = model_render_flags;
        TObjEneDD::clear_global_flag_400();
        model_render_flags &= ~0x810;
        toggle_particle_effect();
        for (i = 0; i < 2; i++) {
            if (arm_flags[i] & 1) {
                re7_berura_detached_part_states[i].hide();
            }
        }
        ((u16 *)berura_node_matrix_ptr_a)[0] = (u16)((u32)(node2_color) >> 16);
        ((u16 *)berura_node_matrix_ptr_a)[1] = (u16)(node2_color);
        berura_node_matrix_ptr_b[0] = node1_color;
        berura_node_matrix_ptr_b[1] = node1_color >> 16;
        belra_uv_animation_buffer->scroll_uvs(texture_scroll, 0);
        fade = &camera_fades[cam];
        fade->update();
        cam = fade->updateFromCamera(&body_center);
        set_texture_list(texlist);
        push_matrix();
        post_translate_matrix(&position.x);
        rotate_matrix_y(NULL, rotation.y);
        if (mode == 5) {
            re7_berura_demo_state = 0;
            berura_node_saved_render_flags = 0;
            re7_berura_demo_camera_ptr = hand_positions;
            hand_positions[0].x = 15.0f;
            hand_positions[0].y = 0.0f;
            hand_positions[0].z = 10.0f;
            hand_positions[1].x = 15.0f;
            hand_positions[1].y = 0.0f;
            hand_positions[1].z = -10.0f;
            berura_demo_flag = (arm_flags[0] >> 2) & 1;
            re7_berura_demo_flag = (arm_flags[1] >> 2) & 1;
            re7_berura_demo_target = &arm_fade;
            if (cam != 0) {
                re7_berura_demo_flag = 0;
                berura_demo_flag = 0;
                fade->set_flags_and_apply_damage_color();
                draw_arms = 1;
                if (defer_render() != 0) {
                    draw_arms = 0;
                }
                if (draw_arms != 0) {
                    set_chunk_model_node_callback(TObjEneRe7Berura::demo_frame_callback);
                    draw();
                    set_chunk_model_node_callback(0);
                }
                fade->clear_flag_and_notify();
            } else {
                set_chunk_model_node_callback(TObjEneRe7Berura::demo_frame_callback);
                if (visible == 1) {
                    draw();
                } else {
                    draw_motion_model();
                }
                set_chunk_model_node_callback(0);
            }
        } else {
            re7_berura_demo_state = 0;
            berura_node_saved_render_flags = 0;
            if (status_flags & 2) {
                if (body_fade.has_visible_opacity() != 0) {
                    body_fade.set_flags_and_apply_damage_color();
                    draw_body = 1;
                    if (defer_render() != 0) {
                        draw_body = 0;
                    }
                    if (draw_body != 0) {
                        set_chunk_model_node_callback(TObjEneRe7Berura::advance_state);
                        draw();
                        set_chunk_model_node_callback(0);
                    }
                    body_fade.clear_flag_and_notify();
                }
            } else if (cam != 0) {
                fade->set_flags_and_apply_damage_color();
                set_chunk_model_node_callback(TObjEneRe7Berura::advance_state);
                draw();
                set_chunk_model_node_callback(0);
                fade->clear_flag_and_notify();
            } else if (visible == 1) {
                draw();
            } else {
                draw_motion_model();
            }
        }
        pop_matrix();
        update_primary_light();
        for (arm = 0; arm < 2; arm++) {
            if (arm_flags[arm] & 1) {
                re7_berura_detached_part_states[arm].show();
            }
        }
        end_effect_render();
        model_render_flags = saved_model_render_flags;
        return;
    }
    if (mode == 5) {
        for (hand = 0; hand < 2; hand++) {
            VecCopy(&hand_positions[hand], &position);
        }
    }
}
