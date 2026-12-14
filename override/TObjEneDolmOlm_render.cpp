// sonar-override: psov3 .text:0x803021AC seam
// The game stores a byte of a material's colour in its body's chunk polygon list for its draw, and stores
// the word it read back after it, in a list no draw on the kit reads. Each store and each read of those bytes is
// the models' seam's (preburst_models_store16 and preburst_models_load16, seam/models.cpp): the console's bytes at the
// console's offsets, kept as values that the models' draws take (sl_ninja_list_write), and read back as the console
// reads them; no model byte is written. Everything else is the game's. Nothing retires it: it is the seam of a write
// into a model.
#include "preburst_seam.h"
void TObjEneDolmOlm::render() {
    s32 vis;
    s16 saved;
    if (actorFlags & ACTOR_FLAG_HIDDEN) {
        return;
    }
    if (is_split_screen()) {
        TCameraCtrl::get_camera_mode();
    }
    vis = classify_actor_view_detail(200.0f, 400.0f, 30.0f);
    if (vis != 0 && render_model_if_visible() == 0) {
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
            switch (mode) {
            case MODE_APPEAR:
            case MODE_IDLE:
            case MODE_DEAD:
            case MODE_RETIRE_CORPSE: {
                s16 t;
                s16 *chunk = model->child->sibling->chunk_model->polygon_list;
                t = (s16)preburst_models_load16(&chunk[3]);
                saved = t;
                preburst_models_store16(&chunk[3], (u8)t);
                break;
            }
            }
            toggle_particle_effect();
            dolm_olm_effect_render_state = 0;
            set_chunk_model_node_callback(toggle_effect_render);
            if (appearing == 1) {
                if (fade.has_visible_opacity()) {
                    saved_model_render_flags = model_render_flags;
                    saved_chunk_polygon_flags_and_mask = chunk_polygon_flags_and_mask;
                    saved_chunk_polygon_flags_or_mask = chunk_polygon_flags_or_mask;
                    fade.set_flags_and_apply_damage_color();
                    if (defer_render() == 0) {
                        model_render_flags |= 1;
                        draw();
                        model_render_flags &= ~1;
                    }
                    fade.clear_flag_and_notify();
                    chunk_polygon_flags_and_mask = saved_chunk_polygon_flags_and_mask;
                    chunk_polygon_flags_or_mask = saved_chunk_polygon_flags_or_mask;
                    model_render_flags = saved_model_render_flags;
                }
            } else if (vis == 1) {
                draw();
            } else {
                draw_motion_model();
            }
            set_chunk_model_node_callback(NULL);
            end_effect_render();
            switch (mode) {
            case MODE_APPEAR:
            case MODE_IDLE:
            case MODE_DEAD:
            case MODE_RETIRE_CORPSE:
                preburst_models_store16(&model->child->sibling->chunk_model->polygon_list[3], saved);
                break;
            }
        }
        pop_matrix();
        model_render_flags &= ~1;
        restore_scene_lighting();
        switch (mode) {
        case MODE_APPEAR:
        case MODE_IDLE:
        case MODE_DEAD:
        case MODE_RETIRE_CORPSE:
            break;
        default:
            if (!(floor_flags & 0x4000)) {
                Vec v;
                v.x = 1.5f;
                v.y = 1.0f;
                v.z = 2.0f;
                draw_ground_shadow(&v, 0);
            }
            break;
        }
    }
}
