// sonar-override: psov3 .text:0x803173D0 seam
// The game stores a material's diffuse colour in a chunk model's polygon list, which no draw on the kit reads. Each
// store is the models' seam's (preburst_models_store32, seam/models.cpp): the console's word at the console's offset,
// its bytes kept as values that the model's draws take (sl_ninja_list_write); no model byte is written. Everything
// else is the game's. Nothing retires it: it is the seam of a write into a model.
#include "preburst_seam.h"
void TObjEneMe3SinowZoa::render_demo() {
    GinjaTextureState *save[3];
    s32 flag;
    NJS_MOTION *motion;
    f32 frame;
    if (get_target_info() != 0) {
        if (starts_stealthed()) {
            debug_printf_at(pack_debug_text_position(0, 2), sinow_zoa_debug_stelth_enable);
        } else {
            debug_printf_at(pack_debug_text_position(0, 2), sinow_zoa_debug_stelth_disable);
        }
        if (is_outside_visible_range()) {
            debug_printf_at(pack_debug_text_position(15, 2), sinow_zoa_debug_appear_ground);
        } else {
            debug_printf_at(pack_debug_text_position(15, 2), sinow_zoa_debug_appear_roof);
        }
        queue_debug_text(pack_debug_text_position(0, 4), (char *)sinow_zoa_debug_tecniq_attack);
        queue_debug_text(pack_debug_text_position(0, 3), (char *)sinow_zoa_debug_stelth_on);
        queue_debug_text(pack_debug_text_position(0, 6), (char *)sinow_zoa_debug_stelth_off);
        queue_debug_text(pack_debug_text_position(0, 5), (char *)sinow_zoa_debug_warp);
        if (is_alternate_variant()) {
            debug_printf_at(pack_debug_text_position(0, 9), sinow_zoa_debug_tex_spigell);
        } else {
            debug_printf_at(pack_debug_text_position(0, 9), sinow_zoa_debug_tex_berill);
        }
    }
    flag = is_alternate_variant();
    if (update_object_view_visibility(400.0f, 15.0f) != 0) {
        set_texture_list(texlist);
        toggle_particle_effect();
        if (flag != 0) {
            NJS_TEXNAME *parts = texlist->textures;
            s32 i;
            for (i = 0; i < 3; i++) {
                save[i] = parts[i].texture;
            }
            for (i = 0; i < 3; i++) {
                parts[i].texture = parts[i + 3].texture;
            }
        }
        push_matrix();
        post_translate_matrix(&position.x);
        rotate_matrix_y(0, rotation.y);
        scale_matrix(0, 1.0f, 1.0f, 1.0f);
        {
            s32 i;
            for (i = 0; i < 3; i++) {
                if (me3_sinow_zoa_material_color_pointers[i] != NULL) {
                    preburst_models_store32(me3_sinow_zoa_material_color_pointers[i], 0xB000FFB0);
                }
            }
        }
        if (mode == 0) {
            s32 idx = requested_action;
            if (idx < 0) {
                idx = 0;
            } else if (idx >= 13) {
                idx = 12;
            }
            motion = motion_list[action_table[idx].motion].motion;
            frame = parameters[3];
            if (frame < 0.0f) {
                frame = 0.0f;
            } else if (frame > (motion->nbFrame - 1)) {
                frame = (motion->nbFrame - 1);
            }
            set_motion_packed_rotation();
            draw_model_motion(model, motion, frame);
            clear_motion_packed_rotation();
            current_motion = motion;
            this->frame = frame;
            frame = get_node_height();
            print_float_padded(pack_debug_text_position(0, 7), 5, frame);
        } else {
            model_render_flags &= ~0x400;
        }
        pop_matrix();
        if (flag != 0) {
            s32 i;
            NJS_TEXNAME *parts = texlist->textures;
            for (i = 0; i < 3; i++) {
                parts[i].texture = save[i];
            }
        }
        end_effect_render();
    }
}
