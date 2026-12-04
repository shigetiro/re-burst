// sonar-override: psov3 .text:0x802AF370 enhancement
// The lab capsule's render, its light shown or hidden by the draw distance's answer of the capsule's `active`
// (seam/preburst_seam.h, preburst_distance_talk_active), as the Rico capsule's cone (override/TOCapsuleAncient01_render.cpp):
// a capsule drawn for the drawing further than the game draws it shows its light as far as its body, while the game
// keeps its own `active`. The light's node is the capsules' shared model's, which each render sets before it draws, so
// the game's run of the capsule after the drawing's sets it back. With the setting at its default the seam answers
// `active` and every line is the game's. Nothing in the decompilation retires it: the hook is the port's enhancement.
#include "preburst_seam.h"

void TOCapsuleLabo::render() {
    NJS_OBJECT *body;
    NJS_OBJECT *lid;
    NJS_OBJECT *light;
    visible = update_object_view_visibility(view_range, model_radius);
    if (visible == 1) {
        set_texture_list(texlist);
        if (preburst_distance_talk_active(this) == 1) {
            if (light_node != NULL) {
                light_node->evalflags &= ~NJD_EVAL_HIDE;
            }
        } else if (light_node != NULL) {
            light_node->evalflags |= NJD_EVAL_HIDE;
        }
        body = model;
        push_matrix();
        post_translate_matrix(&position.x);
        rotate_matrix_y(NULL, rotation.y);
        post_translate_matrix(body->pos);
        draw_ginja_model(body->model);
        lid = body->child;
        push_matrix();
        post_translate_matrix(lid->pos);
        rotate_matrix_y(NULL, spin_angle);
        draw_ginja_model(lid->model);
        light = lid->child;
        begin_effect_render();
        post_translate_matrix(light->pos);
        draw_ginja_object(light);
        end_effect_render();
        pop_matrix();
        pop_matrix();
    }
}
