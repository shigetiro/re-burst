// sonar-override: psov3 .text:0x80092CCC seam
// The game stores the diffuse colours of nodes 2 and 1 in the chunk models' polygon lists, which no draw on the kit
// reads. Each store is the models' seam's (preburst_models_store32 and _store16, seam/models.cpp): the console's bytes
// at the console's offsets, kept as values that the models' draws take (sl_ninja_list_write); no model byte is
// written. Everything else is the game's. Nothing retires it: it is the seam of a write into a model.
#include "preburst_seam.h"
void TObjEneRe7Berura::render() {
    RenderFadeState *fade;
    s32 visible;
    s32 cam;
    s32 i;
    s32 draw_arms;
    s32 draw_body;
    s32 arm;
    s32 hand;
    if (check_demo_mode()) {
        render_demo();
        return;
    }
    cam = 0;
    if (is_split_screen()) {
        cam = TCameraCtrl::get_camera_mode();
    }
    if (status_flags & BERURA_HIDDEN) {
        visible = 0;
    } else if (is_online()) {
        visible = classify_actor_view_detail(view_detail_near_depth, view_detail_far_depth, 15.0f);
    } else if (update_object_view_visibility(400.0f, 15.0f) != 0) {
        visible = 1;
    } else {
        visible = 0;
    }
    if (visible != 0) {
        if (mode != STATE_DEATH) {
            Vec v = berura_shadow_scale;
            draw_ground_shadow(&v, 0);
        }
        update_secondary_light();
        saved_model_render_flags = model_render_flags;
        enable_model_depth_write();
        model_render_flags &= ~0x810;
        toggle_particle_effect();
        for (i = 0; i < 2; i++) {
            if (arm_flags[i] & BERURA_ARM_DETACHED) {
                re7_berura_detached_part_states[i].hide();
            }
        }
        preburst_models_store32(berura_node_matrix_ptr_a, node2_color);
        preburst_models_store16(&berura_node_matrix_ptr_b[0], node1_color);
        preburst_models_store16(&berura_node_matrix_ptr_b[1], node1_color >> 16);
        belra_uv_animation_buffer->scroll_uvs(texture_scroll, 0);
        fade = &camera_fades[cam];
        fade->update();
        cam = fade->updateFromCamera(&body_center);
        set_texture_list(texlist);
        push_matrix();
        post_translate_matrix(&position.x);
        rotate_matrix_y(NULL, rotation.y);
        if (mode == STATE_PUNCH) {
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
                    set_chunk_model_node_callback(demo_frame_callback);
                    draw();
                    set_chunk_model_node_callback(0);
                }
                fade->clear_flag_and_notify();
            } else {
                set_chunk_model_node_callback(demo_frame_callback);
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
            if (status_flags & BERURA_BODY_FADE) {
                if (body_fade.has_visible_opacity()) {
                    body_fade.set_flags_and_apply_damage_color();
                    draw_body = 1;
                    if (defer_render() != 0) {
                        draw_body = 0;
                    }
                    if (draw_body != 0) {
                        set_chunk_model_node_callback(advance_state);
                        draw();
                        set_chunk_model_node_callback(0);
                    }
                    body_fade.clear_flag_and_notify();
                }
            } else if (cam != 0) {
                fade->set_flags_and_apply_damage_color();
                set_chunk_model_node_callback(advance_state);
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
            if (arm_flags[arm] & BERURA_ARM_DETACHED) {
                re7_berura_detached_part_states[arm].show();
            }
        }
        end_effect_render();
        model_render_flags = saved_model_render_flags;
        return;
    }
    if (mode == STATE_PUNCH) {
        for (hand = 0; hand < 2; hand++) {
            VecCopy(&hand_positions[hand], &position);
        }
    }
}
