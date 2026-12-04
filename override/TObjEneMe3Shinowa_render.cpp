// sonar-override: psov3 .text:0x800E4B40 seam
// The game stores a material's diffuse colour in a chunk model's polygon list, which no draw on the kit reads. Each
// store is the models' seam's (preburst_models_store32, seam/models.cpp): the console's word at the console's offset,
// its bytes kept as values that the model's draws take (sl_ninja_list_write); no model byte is written. Everything
// else is the game's. Nothing retires it: it is the seam of a write into a model.
#include "preburst_seam.h"
void TObjEneMe3Shinowa::render() {
    s32 detail;
    s32 draw;
    s32 i;
    if (check_demo_mode()) {
        render_demo();
        return;
    }
    is_gold_enabled();
    if (behavior_flags & 2) {
        detail = 0;
    } else if (is_online()) {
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
        TObjEneDD::enable_model_depth_write();
        toggle_particle_effect();
        for (i = 0; i < 3; i++) {
            if (TObjEneMe3ShinowaMirage::material_color_pointers[i] != NULL) {
                preburst_models_store32(TObjEneMe3ShinowaMirage::material_color_pointers[i], material_color);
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
    } else if ((get_main_phase() == MAIN_PHASE_ONLINE) || !is_split_screen()) {
        VecCopy(&body_center, &position);
    }
    end_effect_render();
}
