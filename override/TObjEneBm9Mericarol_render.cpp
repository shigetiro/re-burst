// sonar-override: psov3 .text:0x802CE8CC seam
// The game stores a byte of a material's colour in a chunk polygon list of its body for its draw, and
// stores the word it read back after it, into its neighbour node's list, as the console does, in lists no draw on the
// kit reads. Each store and each read of those bytes is
// the models' seam's (preburst_models_store16 and preburst_models_load16, seam/models.cpp): the console's bytes at the
// console's offsets, kept as values that the models' draws take (sl_ninja_list_write), and read back as the console
// reads them; no model byte is written. Everything else is the game's. Nothing retires it: it is the seam of a write
// into a model.
#include "preburst_seam.h"
void TObjEneBm9Mericarol::render() {
    s32 vis;
    RenderFadeState *fade;
    s16 saved;
    s32 detail;
    s32 cam;
    GinjaTextureState *s0;
    GinjaTextureState *s1;
    GinjaTextureState *s2;
    s16 *plist;
    if (check_demo_mode()) {
        draw_color_variant();
        return;
    }
    cam = 0;
    if (is_split_screen()) {
        cam = TCameraCtrl::get_camera_mode();
    }
    fade = &camera_fades[cam];
    fade->update();
    vis = fade->updateFromCamera(&body_center);
    if (this->mode == STATE_DESTROY) {
        return;
    }
    if (is_online()) {
        if (get_current_floor_area() == AREA_TOWER) {
            detail = classify_actor_view_detail(600.0f, 600.0f, 20.0f);
        } else {
            detail = classify_actor_view_detail(view_detail_near_depth, view_detail_far_depth, 20.0f);
        }
    } else if (update_object_view_visibility(400.0f, 20.0f) != 0) {
        detail = 1;
    } else {
        detail = 0;
    }
    if (detail == 0) {
        return;
    }
    if (this->mode != STATE_DIE) {
        Vec v = mericarol_shadow_scale;
        draw_ground_shadow(&v, 0);
    }
    update_secondary_light();
    switch (get_species()) {
    case SPECIES_MERIKLE:
        s0 = texlist->textures[0].texture;
        s1 = texlist->textures[1].texture;
        s2 = texlist->textures[2].texture;
        texlist->textures[0].texture = texlist->textures[3].texture;
        texlist->textures[1].texture = texlist->textures[4].texture;
        texlist->textures[2].texture = texlist->textures[5].texture;
        break;
    case SPECIES_MERICUS:
        s0 = texlist->textures[0].texture;
        s1 = texlist->textures[1].texture;
        s2 = texlist->textures[2].texture;
        texlist->textures[0].texture = texlist->textures[6].texture;
        texlist->textures[1].texture = texlist->textures[7].texture;
        texlist->textures[2].texture = texlist->textures[8].texture;
        break;
    }
    saved_model_render_flags = model_render_flags;
    set_texture_list(texlist);
    push_matrix();
    post_translate_matrix(&position.x);
    rotate_matrix_y(0, rotation.y);
    set_alpha_ref_override(0);
    enable_model_depth_write();
    translate_matrix(0, 0.0f, draw_offset_y, 0.0f);
    mericarol_node_counter = 0;
    toggle_particle_effect();
    if (!(flags & 0x10)) {
        plist = model->child->sibling->sibling->sibling->chunk_model->polygon_list;
        saved = (s16)preburst_models_load16(&plist[5]);
        preburst_models_store16(&plist[5], (u8)preburst_models_load16(&plist[5]));
        set_chunk_model_node_callback(update_particle_effect);
    }
    if (flags & 8) {
        if (appear_fade.has_visible_opacity()) {
            appear_fade.set_flags_and_apply_damage_color();
            if (defer_render() == 0) {
                draw();
            }
            appear_fade.clear_flag_and_notify();
        }
    } else if (vis != 0) {
        fade->set_flags_and_apply_damage_color();
        if (defer_render() == 0) {
            if (detail == 1) {
                draw();
            } else {
                draw_motion_model();
            }
        }
        fade->clear_flag_and_notify();
    } else if (detail == 1) {
        draw();
    } else {
        draw_motion_model();
    }
    if (!(flags & 0x10)) {
        set_chunk_model_node_callback(NULL);
        preburst_models_store16(&model->child->sibling->sibling->chunk_model->polygon_list[5], saved);
    }
    end_effect_render();
    restore_alpha_ref();
    pop_matrix();
    model_render_flags = saved_model_render_flags;
    update_primary_light();
    if (get_species() != SPECIES_MERICAROL) {
        texlist->textures[0].texture = s0;
        texlist->textures[1].texture = s1;
        texlist->textures[2].texture = s2;
    }
}
