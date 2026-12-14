// sonar-override: psov3 .text:0x80205078 interpolation
// A map section's animated objects, each entry marked as its own keyed sub-part of its section (seam/objects.cpp,
// preburst_object_begin_part), matching override/TScene_render_static_map_section.cpp: multiple sections share
// identical animated models, so keying each entry by (section, index) prevents culling or unseen shadow/light passes
// from shifting sl_owner_id ordinals and blending one section's animated prop into another's on interpolated subframes.
// Everything else is the game's. Nothing in the decompilation retires it: the marks are the presenter's, which the
// console has not.
#include "preburst_seam.h"

void TScene::render_animated_map_section(SceneMaterialSection *scene_material_section, s32 flagged_only) {
    TEffIndirect *texture;
    SceneMaterialAnimated *e;
    s32 i;
    NJS_OBJECT *node;
    for (i = 0, e = scene_material_section->animated; i < scene_material_section->animatedCount; i++, e++) {
        if ((flagged_only != 0) && (!(e->flags & 0x10000))) {
            continue;
        }
        if (e->node == 0) {
            continue;
        }
        if (e->motion == 0) {
            continue;
        }
        if ((reflection_pass_active == 1) && (!(e->flags & 0x100))) {
            continue;
        }
        if ((reflection_pass_active == 0) && (e->flags & 0x100)) {
            continue;
        }
        preburst_object_begin_part(scene_material_section, (static_cast<uint64_t>(static_cast<uint32_t>(i)) << 1) | 1u);
        if (e->flags & 1) {
            begin_effect_render();
        }
        if (e->flags & 2) {
            model_render_flags |= 1;
        }
        node = resolve_indirect_object_record(this, e);
        if (e->flags & 0x10) {
            Vec v;
            Angle3 a;
            v.x = node->pos[0];
            v.y = node->pos[1];
            v.z = node->pos[2];
            vec3_add_to(&v, &scene_material_section->position);
            a.x = node->ang[0] + scene_material_section->angles[0];
            a.y = node->ang[1] + scene_material_section->angles[1];
            a.z = node->ang[2] + scene_material_section->angles[2];
            render_projected_shadow_receiver(&v.x, &a.x);
        }
        if (map_section_render_callback != 0) {
            Vec v;
            Angle3 a;
            v.x = node->pos[0];
            v.y = node->pos[1];
            v.z = node->pos[2];
            vec3_add_to(&v, &scene_material_section->position);
            a.x = node->ang[0] + scene_material_section->angles[0];
            a.y = node->ang[1] + scene_material_section->angles[1];
            a.z = node->ang[2] + scene_material_section->angles[2];
            map_section_render_callback(&v, &a, e->flags);
        }
        if (e->flags & 0x200) {
            SceneIndirectRecord *m = e->indirect;
            if (m != 0) {
                TEffIndirect *tex = m->effect;
                if (tex != 0) {
                    enable_indirect_tev(texture = tex, m->sampler, m->scale, 0);
                    set_texture_list(scene_material_root->texlist);
                    set_material_alpha_compare_reference(scene_material_root->flags);
                    draw_ginja_model_with_motion(node, e->motion, e->frame);
                    disable_indirect_tev(texture, 0);
                }
            }
        } else if (is_split_screen_active() == 1) {
            set_material_alpha_compare_reference(scene_material_root->flags);
            draw_ginja_object(node);
        } else {
            set_material_alpha_compare_reference(scene_material_root->flags);
            draw_ginja_model_with_motion(node, e->motion, e->frame);
        }
        if (e->flags & 0x10) {
            apply_single_screen_state();
        }
        if (e->flags & 2) {
            model_render_flags &= ~1;
        }
        if (e->flags & 1) {
            end_effect_render();
        }
        if (active_scene_callback != 0) {
            active_scene_callback(e->flags);
        }
        preburst_object_end();
    }
}
