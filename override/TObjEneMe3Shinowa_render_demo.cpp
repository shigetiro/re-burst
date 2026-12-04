// sonar-override: psov3 .text:0x800E47DC seam
// The game stores a material's diffuse colour in a chunk model's polygon list, which no draw on the kit reads. Each
// store is the models' seam's (preburst_models_store32, seam/models.cpp): the console's word at the console's offset,
// its bytes kept as values that the model's draws take (sl_ninja_list_write); no model byte is written. Everything
// else is the game's. Nothing retires it: it is the seam of a write into a model.
#include "preburst_seam.h"
void TObjEneMe3Shinowa::render_demo() {
    s32 gold;
    NJS_TEXNAME *textures;
    GinjaTextureState *saved_texaddr[3];
    s32 i;
    if (get_target_info() != 0) {
        if (is_mirage_enabled()) {
            debug_printf_at(pack_debug_text_position(0, 0), "MIRAGE:ENABLE");
        } else {
            debug_printf_at(pack_debug_text_position(0, 0), "MIRAGE:DISABLE");
        }
        if (is_gold_enabled()) {
            debug_printf_at(pack_debug_text_position(0, 1), "TEX:GOLD");
        } else {
            debug_printf_at(pack_debug_text_position(0, 1), "TEX:NORMAL");
        }
    }
    gold = is_gold_enabled();
    if (update_object_view_visibility(400.0f, 15.0f) != 0) {
        set_texture_list(texlist);
        toggle_particle_effect();
        if (gold != 0) {
            textures = texlist->textures;
            for (i = 0; i < ARRAY_COUNT(saved_texaddr); i++) {
                saved_texaddr[i] = textures[i + 3].texture;
            }
            for (i = 0; i < 3; i++) {
                textures[i + 3].texaddr = textures[i].texaddr;
            }
        }
        push_matrix();
        post_translate_matrix(&position.x);
        rotate_matrix_y(0, rotation.y);
        scale_matrix(0, 1.0f, 1.0f,
                     1.0f);
        for (i = 0; i < 3; i++) {
            if (TObjEneMe3ShinowaMirage::material_color_pointers[i] != NULL) {
                preburst_models_store32(TObjEneMe3ShinowaMirage::material_color_pointers[i], 0xB000FFB0);
            }
        }
        if (mode == 0) {
            s32 action = (s32)parameters[2];
            NJS_MOTION *motion;
            f32 at_frame;
            if (action < 0) {
                action = 0;
            } else if (action >= 11) {
                action = 10;
            }
            motion = motion_list[action_table[action].motion].motion;
            at_frame = parameters[3];
            if (at_frame < 0.0f) {
                at_frame = 0.0f;
            } else if (at_frame > (motion->nbFrame - 1)) {
                at_frame = (motion->nbFrame - 1);
            }
            set_motion_packed_rotation();
            draw_model_motion(model, motion, at_frame);
            clear_motion_packed_rotation();
            current_motion = motion;
            frame = at_frame;
            print_float_padded(pack_debug_text_position(0, 4), 5, get_node_world_y());
        } else {
            model_render_flags &= ~0x400;
            draw_chunk_object(model);
        }
        pop_matrix();
        if (gold != 0) {
            textures = texlist->textures;
            for (i = 0; i < ARRAY_COUNT(saved_texaddr); i++) {
                textures[i + 3].texture = saved_texaddr[i];
            }
        }
        end_effect_render();
    }
}
