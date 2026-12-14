// sonar-override: psov3 .text:0x800A7CA4 seam
// The game stores a byte of a material's colour in its body's chunk polygon list for its draw, and stores
// the word it read back after it, in a list no draw on the kit reads. Each store and each read of those bytes is
// the models' seam's (preburst_models_store16 and preburst_models_load16, seam/models.cpp): the console's bytes at the
// console's offsets, kept as values that the models' draws take (sl_ninja_list_write), and read back as the console
// reads them; no model byte is written. Everything else is the game's. Nothing retires it: it is the seam of a write
// into a model.
#include "preburst_seam.h"
void TObjEneDimedian::render() {
    s16 saved;
    s32 vis;
    s32 fading;
    s32 camera;
    s32 d;
    s32 doDraw;
    Vec pos;
    if (actor_frame_tick != dimedian_last_draw_tick[variant]) {
        dimedian_last_draw_tick[variant] = actor_frame_tick;
        scroll_chunk_plist_uvs(dimedian_resource_handles[variant], 14, 0, 0);
    }
    camera = 0;
    if (is_split_screen()) {
        camera = TCameraCtrl::get_camera_mode();
    }
    vis = classify_actor_view_detail(200.0f, 400.0f, 30.0f);
    if (vis == 0) {
        return;
    }
    fading = 0;
    if (TObjEneDD::check_v2_mode()) {
        camera_fades[camera].update();
        fading = camera_fades[camera].updateFromCamera(&body_center);
    }
    select_actor_lighting(this);
    set_texture_list(texlist);
    push_matrix();
    post_translate_matrix(&position.x);
    rotate_matrix_y(0, rotation.y);
    if (check_demo_mode() == 1) {
        draw_chunk_object(model);
    } else {
        switch (mode) {
        case MODE_APPEAR:
        case MODE_IDLE:
        case MODE_DEAD: {
            s16 *strip = model->child->sibling->chunk_model->polygon_list;
            saved = (s16)preburst_models_load16(&strip[3]);
            preburst_models_store16(&strip[3], (u8)preburst_models_load16(&strip[3]));
            break;
        }
        }
        toggle_particle_effect();
        if (appearing == 1) {
            if (body_fade.has_visible_opacity()) {
                saved_model_render_flags = model_render_flags;
                saved_chunk_polygon_flags_and_mask = chunk_polygon_flags_and_mask;
                saved_chunk_polygon_flags_or_mask = chunk_polygon_flags_or_mask;
                body_fade.set_flags_and_apply_damage_color();
                d = 1;
                if (defer_render() != 0) {
                    d = 0;
                }
                if (d != 0) {
                    draw();
                }
                body_fade.clear_flag_and_notify();
                chunk_polygon_flags_and_mask = saved_chunk_polygon_flags_and_mask;
                chunk_polygon_flags_or_mask = saved_chunk_polygon_flags_or_mask;
                model_render_flags = saved_model_render_flags;
            }
        } else {
            doDraw = 1;
            if (fading != 0) {
                camera_fades[camera].set_flags_and_apply_damage_color();
                if (defer_render() != 0) {
                    doDraw = 0;
                }
            }
            if (doDraw != 0) {
                if (vis == 1) {
                    draw();
                } else {
                    draw_motion_model();
                }
            }
            if (fading != 0) {
                camera_fades[camera].clear_flag_and_notify();
            }
        }
        end_effect_render();
        switch (mode) {
        case MODE_APPEAR:
        case MODE_IDLE:
        case MODE_DEAD:
            preburst_models_store16(&model->child->sibling->chunk_model->polygon_list[3], saved);
            break;
        }
    }
    pop_matrix();
    restore_scene_lighting();
    switch (mode) {
    case MODE_APPEAR:
    case MODE_IDLE:
    case MODE_DEAD:
    case MODE_RETIRE_CORPSE:
        break;
    default:
        pos.x = 1.5f;
        pos.y = 1.0f;
        pos.z = 2.0f;
        draw_ground_shadow(&pos, 0);
        break;
    }
}
