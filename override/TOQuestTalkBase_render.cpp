// sonar-override: psov3 .text:0x80169E30 enhancement
// The talk objects' render, the model drawn with its motion (lit) while the draw distance's answer of the object's
// `active` is 1 (seam/preburst_seam.h, preburst_distance_talk_active), as the Rico capsule's cone
// (override/TOCapsuleAncient01_render.cpp): an object drawn for the drawing further than the game draws it shows its
// lit model as far as it is drawn, while the game keeps its own `active`. With the setting at its default the seam
// answers `active` and every line is the game's. Nothing in the decompilation retires it: the hook is the port's
// enhancement.
#include "preburst_seam.h"

void TOQuestTalkBase::render() {
    visible = update_object_view_visibility(view_range, model_radius);
    if (visible == 1) {
        push_matrix();
        post_translate_matrix(&position.x);
        rotate_matrix_y(NULL, rotation.y);
        set_texture_list(reinterpret_cast<NJS_TEXLIST *>(texlist));
        if (preburst_distance_talk_active(this) == 1) {
            if (motion != NULL) {
                draw_model_motion(model, motion, animation_frame);
            } else {
                draw_chunk_object(model);
            }
        } else {
            draw_chunk_model(model->model);
        }
        pop_matrix();
    }
}
