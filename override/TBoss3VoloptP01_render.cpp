// sonar-override: psov3 .text:0x80043B48 seam
// The game stores bytes of a material's colour in a chunk model's polygon list, which no draw on the kit reads. Each
// store is the models' seam's (preburst_models_store8, seam/models.cpp): the console's byte at the console's offset,
// kept as a value that the model's draws take (sl_ninja_list_write); no model byte is written. Everything else is the
// game's. Nothing retires it: it is the seam of a write into a model.
#include "preburst_seam.h"
void TBoss3VoloptP01::render() {
    u32 flags;

    if (!(actorFlags & ACTOR_FLAG_HIDDEN) && update_object_view_visibility(400.0f, 40.0f) != 0) {
        set_texture_list(texlist);
        select_actor_lighting(this);
        toggle_particle_effect();
        push_matrix();
        if (check_demo_mode() == 1) {
            post_translate_matrix(&position.x);
            rotate_matrix_y(0, rotation.y);
            draw_chunk_object(model);
        } else {
            translate_matrix(0, position.x, position.y + y_offset, position.z);
            rotate_matrix_y(0, rotation.y);
            flags = behavior_flags;
            if (flags & BEHAVIOR_FLAG_BROKEN) {
                draw_chunk_model(model->child->model);
            } else {
                if (flags & BEHAVIOR_FLAG_PRIMARY_ATTACKING) {
                    preburst_models_store8(&volopt_p01_breakup_color_ptr[7],
                                           255.0f * fabs_float(sin_table_lookup(pulse_angle)));
                    preburst_models_store8(&volopt_p01_breakup_color_ptr[4], 0);
                    preburst_models_store8(&volopt_p01_breakup_color_ptr[5], 0);
                } else {
                    preburst_models_store8(&volopt_p01_breakup_color_ptr[7], 0);
                    preburst_models_store8(&volopt_p01_breakup_color_ptr[4], 0xCC);
                    preburst_models_store8(&volopt_p01_breakup_color_ptr[5], 0xFF);
                }
                draw();
            }
        }
        pop_matrix();
        restore_scene_lighting();
        end_effect_render();
    }
}
