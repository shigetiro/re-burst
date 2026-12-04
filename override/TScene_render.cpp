// sonar-override: psov3 .text:0x80205920 enhancement
// The map's draw, its culling by the camera's distance asking the draw distance's seam (seam/preburst_seam.h, The draw
// distance): the game marks the sections it draws (flag 0x10000) by cull mode, and in modes 0 and 2
// (cull_sections_within_map_radius; update_room_visibility_from_camera, with check_object_in_view_cone and its fall
// back to mode 0) it hides a section or a listed room farther from the camera than the scene root's radius. While the
// seam draws the scene for the drawing, the drawing culls with that radius times sonar.video.draw_distance's factor
// (preburst_distance_factor), draws, and culls again with the game's radius, so the marks, which lie in the scene file
// outside the scene's pool block, and the block's visible_section_count are the game's when its draw ends. The game
// culls in the opaque pass and draws the translucent pass with those marks; the drawing culls in both, as the
// translucent pass must take the far sections too. Mode 1 (cull_sections: online and split-screen Forest, with
// per-object depths) and mode 3 (update_records_in_range: the reflection pass alone) stay the game's, and so does the
// 10000 view depth of a room's objects (update_room_object_visibility), which is no use of the radius.
// With the display wider than 4:3 or sonarlib's shadows or added lights drawn (preburst_distance_reaches), the drawing
// in modes 0 and 2 also keeps what the cull hides beside or behind the eye that lies near enough to the view to show
// in it, light it or cast a shadow into it (preburst_distance_near): a section (mode 0, and mode 2 where the camera
// stands in no listed room and the game falls back to mode 0) or a room the camera's room lists, or a section that is
// no room (mode 2, check_object_in_view_cone), within the radius; and a room's object, which
// update_room_object_visibility hides behind the eye (is_in_view_depth) by its centre.
// No class fix exists for it below this function: the root's radius is the far value of every cull, read from the scene
// file in each, and this is where the culls are chosen; scaling it here for the drawing is one hook for both modes, and
// the marks the culls leave are where what they hid behind the eye is found again.
// With the settings at their defaults (the game's draw distance, widescreen off, no shadows or added lights) the seam
// answers 1 and 0 and every line is the game's. Nothing in the decompilation retires it: the hook is the port's
// enhancement.
#include "preburst_seam.h"

// The room visibility table update_room_visibility_from_camera reads (TScene.cpp's, loaded with the floor).
extern void *floor_bin_buffer;

namespace {

// Whether the drawing keeps a thing at `at` in the world the cull hid, by its sphere about the place the game's
// current matrix (the camera's, as the culls take it) puts it in the eye's space.
bool near_view(TScene *scene, const f32 *at, f32 radius) {
    Vec world = {at[0], at[1], at[2]};
    Vec view;
    matrix_mult_vec(NULL, &world, &view);
    return preburst_distance_near(scene, &view.x, radius) != 0;
}

// A room's object update_room_object_visibility hid behind the eye, as is_node_visible finds it.
bool near_node(TScene *scene, NJS_OBJECT *node) {
    if (node == NULL || node->model == NULL) {
        return false;
    }
    Vec view;
    matrix_mult_vec(NULL, (Vec *)node->pos, &view);
    return view.z > 0.0f && preburst_distance_near(scene, &view.x, static_cast<SceneModel *>(node->model)->radius);
}

// The rooms update_room_visibility_from_camera lists for the camera's room (its table's ids, `count` of them), or NULL
// where the camera stands in none listed and the game falls back to cull_sections_within_map_radius.
const s16 *listed_rooms(s32 *count) {
    const s32 room = find_section_at_position(&camera_ctrl_instance->pos);
    const auto *table = static_cast<const RoomVisibilityTable *>(floor_bin_buffer);
    if (room < 0 || table == NULL) {
        return NULL;
    }
    for (s32 i = 0; i < table->count; i++) {
        const RoomVisibilityEntry &entry = table->entries[i];
        if (entry.id == room) {
            const auto *ids = reinterpret_cast<const s16 *>(reinterpret_cast<const u8 *>(table) +
                                                             table->count * sizeof(RoomVisibilityEntry) +
                                                             offsetof(RoomVisibilityTable, entries));
            *count = entry.count;
            return ids + entry.start;
        }
    }
    return NULL;
}

// Marks for the drawing what the cull of `mode` (0 or 2) hid behind the eye within `far` across the ground that lies
// near the view (preburst_distance_near).
void keep_near(TScene *scene, s32 mode, f32 far) {
    SceneMaterialSection *sec = scene_material_root->sections;
    for (s32 i = 0; i < scene_material_root->count; i++, sec++) {
        if (!(sec->flags & 0x80000)) {
            continue;
        }
        SceneMaterialStatic *object = sec->objects;
        for (s32 k = 0; k < sec->count; k++, object++) {
            if (object->node != NULL && !(object->flags & 0x10000) &&
                near_node(scene, resolve_indirect_node_record(scene, object))) {
                object->flags |= 0x10000;
            }
        }
        SceneMaterialAnimated *anim = sec->animated;
        for (s32 k = 0; k < sec->animatedCount; k++, anim++) {
            if (anim->node != NULL && !(anim->flags & 0x10000) &&
                near_node(scene, resolve_indirect_object_record(scene, anim))) {
                anim->flags |= 0x10000;
            }
        }
    }
    s32 listed = 0;
    const s16 *ids = mode == 2 ? listed_rooms(&listed) : NULL;
    const auto keep = [&](SceneMaterialSection *section) {
        if (section == NULL || (section->flags & (0x10000 | 0x80000)) ||
            xz_distance_squared(&section->position, &camera_ctrl_instance->pos) >= far * far ||
            !near_view(scene, &section->position.x, section->radius)) {
            return;
        }
        section->flags |= 0x10000;
        if (ids == NULL) {
            scene->visible_section_count++; // as cull_sections_within_map_radius counts what it marks
        }
    };
    if (ids != NULL) {
        // The listed rooms, and what check_object_in_view_cone hid of the sections that are no room.
        for (s32 j = 0; j < listed; j++) {
            keep(find_scene_room_by_id(ids[j]));
        }
    }
    sec = scene_material_root->sections;
    for (s32 i = 0; i < scene_material_root->count; i++, sec++) {
        if (ids == NULL || sec->id < 0) {
            keep(sec);
        }
    }
}

} // namespace

void TScene::render() {
    static void (TScene::*tbl[4])() = {
        &TScene::cull_sections_within_map_radius,
        &TScene::cull_sections,
        &TScene::update_room_visibility_from_camera,
        &TScene::update_records_in_range,
    };
    s32 i;

    if (floor_scene_ready_flag != 0 && scene_material_root != NULL) {
        const f32 factor = preburst_distance_factor(this);
        const int reaches = preburst_distance_reaches(this);
        s32 drawing = -1;
        if ((factor != 1.0f || reaches) && scene_material_root->radius > 0.0f) {
            drawing = get_cull_mode();
            if (drawing != 0 && drawing != 2) {
                drawing = -1;
            }
        }
        if (drawing >= 0) {
            const f32 radius = scene_material_root->radius;
            for (i = 0; i < scene_material_root->count; i++) {
                scene_material_root->sections[i].flags &= ~0x10000;
            }
            scene_material_root->radius = radius * factor;
            (this->*tbl[drawing])();
            scene_material_root->radius = radius;
            if (reaches) {
                keep_near(this, drawing, radius * factor);
            }
            render_map_sections();
            for (i = 0; i < scene_material_root->count; i++) {
                scene_material_root->sections[i].flags &= ~0x10000;
            }
            (this->*tbl[drawing])();
        } else {
            if (TMainTask::get_render_pass() == 0) {
                for (i = 0; i < scene_material_root->count; i++) {
                    scene_material_root->sections[i].flags &= ~0x10000;
                }
                (this->*tbl[get_cull_mode()])();
            }
            render_map_sections();
        }
        set_material_alpha_compare_reference(0xBF);
    }
}
