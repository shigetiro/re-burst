// sonar-override: psov3 .text:0x8031786C seam
// The game stores a material's diffuse colour in a chunk model's polygon list, which no draw on the kit reads. Each
// store is the models' seam's (preburst_models_store32, seam/models.cpp): the console's word at the console's offset,
// its bytes kept as values that the model's draws take (sl_ninja_list_write); no model byte is written. Everything
// else is the game's. Nothing retires it: it is the seam of a write into a model.
#include "preburst_seam.h"
void TObjEneMe3SinowZoa::render() {
    s32 detail;
    s32 draw;
    s32 i;

    if (check_demo_mode()) {
        this->render_demo();
        return;
    }
    is_alternate_variant();
    if (this->behavior_flags & 2) {
        detail = 0;
    } else if (is_online()) {
        detail = this->classify_actor_view_detail(view_detail_near_depth, view_detail_far_depth, 15.0f);
    } else if (this->update_object_view_visibility(400.0f, 15.0f) != 0) {
        detail = 1;
    } else {
        detail = 0;
    }
    if (detail != 0) {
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
            enable_model_depth_write();
        }
        toggle_particle_effect();
        set_texture_list(this->texlist);
        for (i = 0; i < 3; i++) {
            if (me3_sinow_zoa_material_color_pointers[i] != NULL) {
                preburst_models_store32(me3_sinow_zoa_material_color_pointers[i], this->material_color);
            }
        }
        draw = 1;
        if (this->try_run_effect_m6() != 0) {
            if (defer_render() != 0) {
                draw = 0;
            } else if (this->stealthed != 0) {
                draw = 0;
            }
        } else if (this->fade.has_partial_opacity()) {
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
            if (detail == 1) {
                this->draw();
            } else {
                this->draw_motion_model();
            }
            pop_matrix();
        }
        if (this->try_run_effect_m7() == 0 && this->fade.has_partial_opacity()) {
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
