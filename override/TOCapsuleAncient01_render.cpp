// sonar-override: psov3 .text:0x8015A2B8 enhancement
// The Rico capsule's render, its lid, the yellow cone, drawn while the draw distance's answer of the capsule's `active`
// is 1 (seam/preburst_seam.h, preburst_distance_talk_active): the game's update sets `active` while a player stands
// within 70 across the ground, which offers the talk, and a capsule drawn for the drawing further than the game draws
// it shows its cone as far as its body, turning by the spin its update steps every tick, while the game keeps its own
// `active`. With the setting at its default the seam answers `active` and every line is the game's. Nothing in the
// decompilation retires it: the hook is the port's enhancement.
#include "preburst_seam.h"

void TOCapsuleAncient01::render() {
    NJS_OBJECT *body;
    NJS_OBJECT *lid;
    visible = update_object_view_visibility(view_range, model_radius);
    if (visible == 1) {
        push_matrix();
        post_translate_matrix(&position.x);
        rotate_matrix_y(NULL, rotation.y);
        set_texture_list(texlist);
        body = model;
        translate_matrix(0, body->pos[0], body->pos[1], body->pos[2]);
        draw_ginja_model(body->model);
        if (preburst_distance_talk_active(this) == 1) {
            begin_effect_render();
            lid = body->child;
            push_matrix();
            translate_matrix(0, lid->pos[0], lid->pos[1], lid->pos[2]);
            rotate_matrix_y(NULL, spin_angle);
            draw_ginja_model(lid->model);
            pop_matrix();
            end_effect_render();
        }
        pop_matrix();
    }
}
