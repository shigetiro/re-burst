// sonar-override: psov3 .text:0x8020533C interpolation
// A map section's static objects, each entry marked as its own keyed sub-part of its section (seam/objects.cpp,
// preburst_object_begin_part): multiple sections across a floor share identical template models (NJS_OBJECT *), so
// drawing them all under the single TScene owner collides their sequential sl_owner_id ordinals whenever culling or
// unseen shadow/light passes add, remove, or reorder a section, causing rooms, doorways, and rocks to interpolate
// across the map on interpolated subframes. Keying each draw by (section, index) gives every static map part its own
// deterministic identity independent of sibling culling. Everything else is the game's. Nothing in the decompilation
// retires it: the marks are the presenter's, which the console has not.
#include "preburst_seam.h"

void TScene::render_static_map_section(SceneMaterialSection *scene_material_section, s32 flagged_only) {
    SceneMaterialStatic *e;
    s32 i;
    NJS_OBJECT *node;
    TEffIndirect *tex;

    for (i = 0, e = scene_material_section->objects; i < scene_material_section->count; i++, e++) {
        if (flagged_only != 0 && !(e->flags & 0x10000)) {
            continue;
        }
        if (e->node == NULL) {
            continue;
        }
        if (reflection_pass_active == 1 && !(e->flags & 0x100)) {
            continue;
        }
        if (reflection_pass_active == 0 && (e->flags & 0x100)) {
            continue;
        }
        preburst_object_begin_part(scene_material_section, (static_cast<uint64_t>(static_cast<uint32_t>(i)) << 1) | 0u);
        if (e->flags & 1) {
            begin_effect_render();
        }
        if (e->flags & 2) {
            model_render_flags |= 1;
        }
        if (e->flags & 0x10) {
            NJS_OBJECT *sh = resolve_indirect_node_record(this, e);
            if (sh != NULL) {
                Vec v;
                Angle3 a;
                v.x = sh->pos[0];
                v.y = sh->pos[1];
                v.z = sh->pos[2];
                vec3_add_to(&v, &scene_material_section->position);
                a.x = sh->ang[0] + scene_material_section->angles[0];
                a.y = sh->ang[1] + scene_material_section->angles[1];
                a.z = sh->ang[2] + scene_material_section->angles[2];
                render_projected_shadow_receiver(&v.x, &a.x);
            }
        }
        node = resolve_indirect_node_record(this, e);
        if (map_section_render_callback != NULL) {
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
            if (e->flags & 0x80) {
                SceneIndirectRecord *m = e->indirect;
                if (m != NULL) {
                    play_reflection_particles(m->effect_id);
                } else {
                    play_reflection_particles(-1);
                }
                set_texture_list(scene_material_root->texlist);
                set_material_alpha_compare_reference(scene_material_root->flags);
                draw_ginja_object(node);
                reset_reflection_tev_stages();
            } else if (e->flags & 0x400) {
                SceneIndirectRecord *m = e->indirect;
                if (m != NULL && TMainTask::get_render_pass() == 1) {
                    IndirectDrawRecord l;
                    l.placement.position.x = node->pos[0];
                    l.placement.position.y = node->pos[1];
                    l.placement.position.z = node->pos[2];
                    vec3_add_to(&l.placement.position, &scene_material_section->position);
                    l.placement.angles.x = node->ang[0] + scene_material_section->angles[0];
                    l.placement.angles.y = node->ang[1] + scene_material_section->angles[1];
                    l.placement.angles.z = node->ang[2] + scene_material_section->angles[2];
                    l.texlist = scene_material_root->texlist;
                    l.model = node;
                    l.scene = scene_material_root->flags;
                    l.effect_kind = m->effect_id;
                    TIndirectEffectDrawTask::queue_record(&l);
                }
            } else {
                SceneIndirectRecord *m = e->indirect;
                if (m != NULL) {
                    if (m->effect != NULL) {
                        enable_indirect_tev(tex = m->effect, m->sampler, m->scale, 0);
                        set_texture_list(scene_material_root->texlist);
                        set_material_alpha_compare_reference(scene_material_root->flags);
                        draw_ginja_object(node);
                        disable_indirect_tev(tex, 0);
                    }
                }
            }
        } else {
            set_material_alpha_compare_reference(scene_material_root->flags);
            draw_ginja_object(node);
        }
        if (e->flags & 0x10) {
            TScene::apply_single_screen_state();
        }
        if (e->flags & 2) {
            model_render_flags &= ~1;
        }
        if (e->flags & 1) {
            end_effect_render();
        }
        if (active_scene_callback != NULL) {
            active_scene_callback(e->flags);
        }
        preburst_object_end();
    }
}
