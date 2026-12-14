// sonar-override: psov3 .text:0x800ABDD8 seam
// The game stores bytes of a material's colour in its body's chunk polygon lists for its draw, and stores
// the bytes it read back after it, in lists no draw on the kit reads. Each store and each read of those bytes is
// the models' seam's (preburst_models_store16 and preburst_models_load16, seam/models.cpp): the console's bytes at the
// console's offsets, kept as values that the models' draws take (sl_ninja_list_write), and read back as the console
// reads them; no model byte is written. Everything else is the game's. Nothing retires it: it is the seam of a write
// into a model.
#include "preburst_seam.h"
void TObjEneShark::render() {
    s32 res;
    s32 camera;
    s32 fade;
    s32 v28;
    s16 v27;
    s16 v26;
    if (actorFlags & ACTOR_FLAG_HIDDEN) {
        return;
    }
    camera = 0;
    if (is_split_screen()) {
        camera = TCameraCtrl::get_camera_mode();
    }
    res = classify_actor_view_detail(200.0f, 400.0f, 30.0f);
    if (res == 0) {
        return;
    }
    fade = 0;
    if (TObjEneDD::check_v2_mode()) {
        RenderFadeState *f = &camera_fades[camera];
        f->update();
        fade = f->updateFromCamera(&body_center);
    }
    select_actor_lighting(this);
    model_render_flags |= 1;
    set_texture_list(texlist);
    push_matrix();
    translate_matrix(0, 0.0f, corpse_offset_y, 0.0f);
    post_translate_matrix(&position.x);
    rotate_matrix_y(0, rotation.y);
    if (check_demo_mode() == 1) {
        draw_chunk_object(model);
    } else {
        switch (this->mode) {
        case MODE_APPEAR:
        case MODE_IDLE:
        case MODE_DEAD:
        case MODE_RETIRE_CORPSE: {
            s16 *p = model->child->sibling->chunk_model->polygon_list;
            s16 t = (s16)preburst_models_load16(&p[3]);
            preburst_models_store16(&model->child->sibling->chunk_model->polygon_list[3],
                                    (u8)preburst_models_load16(&p[3]));
            v28 = t;
        } break;
        }
        if (in_group == 0) {
            s16 a;
            s16 b;
            s16 *p = model->child->sibling->sibling->chunk_model->polygon_list;
            a = (s16)preburst_models_load16(&p[2]);
            b = (s16)preburst_models_load16(&p[3]);
            preburst_models_store16(&p[2], -180);
            v26 = a;
            v27 = b;
            preburst_models_store16(&model->child->sibling->sibling->chunk_model->polygon_list[3], -1);
        }
        toggle_particle_effect();
        shark_render_node_index = 0;
        set_chunk_model_node_callback(update_particle_by_phase);
        if (appearing == 1) {
            if (this->fade.has_visible_opacity()) {
                saved_model_render_flags = model_render_flags;
                saved_chunk_polygon_flags_and_mask = chunk_polygon_flags_and_mask;
                saved_chunk_polygon_flags_or_mask = chunk_polygon_flags_or_mask;
                this->fade.set_flags_and_apply_damage_color();
                if (defer_render() == 0) {
                    model_render_flags |= 1;
                    draw();
                    model_render_flags &= ~1;
                }
                this->fade.clear_flag_and_notify();
                chunk_polygon_flags_and_mask = saved_chunk_polygon_flags_and_mask;
                chunk_polygon_flags_or_mask = saved_chunk_polygon_flags_or_mask;
                model_render_flags = saved_model_render_flags;
            }
        } else {
            if (fade != 0) {
                camera_fades[camera].set_flags_and_apply_damage_color();
            }
            if (fade != 0) {
                if (defer_render() == 0) {
                    if (res == 1) {
                        draw();
                    } else {
                        draw_motion_model();
                    }
                }
            } else if (res == 1) {
                draw();
            } else {
                draw_motion_model();
            }
            if (fade != 0) {
                camera_fades[camera].clear_flag_and_notify();
            }
        }
        set_chunk_model_node_callback(0);
        end_effect_render();
        if (in_group == 0) {
            preburst_models_store16(&model->child->sibling->sibling->chunk_model->polygon_list[2], v26);
            preburst_models_store16(&model->child->sibling->sibling->chunk_model->polygon_list[3], v27);
        }
        switch (this->mode) {
        case MODE_APPEAR:
        case MODE_IDLE:
        case MODE_DEAD:
        case MODE_RETIRE_CORPSE:
            preburst_models_store16(&model->child->sibling->chunk_model->polygon_list[3], v28);
            break;
        }
    }
    pop_matrix();
    model_render_flags &= ~1;
    restore_scene_lighting();
    switch (this->mode) {
    case MODE_APPEAR:
    case MODE_IDLE:
    case MODE_DEAD:
    case MODE_RETIRE_CORPSE:
        return;
    default: {
        Vec v;
        v.x = 1.5f;
        v.y = 1.0f;
        v.z = 2.0f;
        draw_ground_shadow(&v, 0);
    }
    }
}
