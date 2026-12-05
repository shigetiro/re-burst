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
// in modes 0 and 2 also keeps a room's object that update_room_object_visibility hides behind the eye
// (is_in_view_depth) by its centre where it lies near enough to the view to show in it, light it or cast a shadow into
// it (preburst_distance_nearness). While shadows or added lights are drawn (preburst_distance_lit), it also keeps what
// the cull hides beside or behind the eye within the radius that lies within their reach of the view: a section (mode
// 0, and mode 2 where the camera stands in no listed room and the game falls back to mode 0) or a room the camera's
// room lists, or a section that is no room (mode 2, check_object_in_view_cone). A room's object that may show in the
// view (preburst_distance_nearness 1) is drawn with what the cull keeps; what lies only within the reach, and every
// section and room kept, are drawn apart after it, marked unseen (preburst_distance_unseen), so that sonarlib draws
// them only into the shadows and the lights: a section, or a room's object with its room's other objects left out,
// where the area draws a room's objects by their marks. The culls hide a section or a room within the radius only by
// its centre, behind the eye or outside a cone about the view, as the console does at every width: drawn in the view,
// the ones whose sphere meets it changed no picture of the Forest and added 8 in 100 to the view's draws.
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

// What keep_near kept for the reach alone, to draw apart: a section's flags, or a room's object's and its room. Past
// unseen_max a thing is kept with what shows.
struct UnseenPart {
    SceneMaterialSection *room;
    u32 *flags;
};
constexpr s32 unseen_max = 1024;
UnseenPart unseen_parts[unseen_max];
s32 unseen_count;

// Keeps a thing the cull hid by its nearness (preburst_distance_nearness): what may show is marked for the draw, what
// lies only within the reach listed to draw apart. Whether it was kept.
bool keep_part(int nearness, SceneMaterialSection *room, u32 *flags) {
    if (nearness == 2 && unseen_count < unseen_max) {
        unseen_parts[unseen_count++] = {room, flags};
    } else if (nearness != 0) {
        *flags |= 0x10000;
    }
    return nearness != 0;
}

// How near the drawing finds a thing at `at` in the world the cull hid, by its sphere about the place the game's
// current matrix (the camera's, as the culls take it) puts it in the eye's space (preburst_distance_nearness).
int near_view(TScene *scene, const f32 *at, f32 radius) {
    Vec world = {at[0], at[1], at[2]};
    Vec view;
    matrix_mult_vec(NULL, &world, &view);
    return preburst_distance_nearness(scene, &view.x, radius);
}

// How near a room's object update_room_object_visibility hid behind the eye lies, as is_node_visible finds it.
int near_node(TScene *scene, NJS_OBJECT *node) {
    if (node == NULL || node->model == NULL) {
        return 0;
    }
    Vec view;
    matrix_mult_vec(NULL, (Vec *)node->pos, &view);
    return view.z > 0.0f
               ? preburst_distance_nearness(scene, &view.x, static_cast<SceneModel *>(node->model)->radius)
               : 0;
}

// Whether the area draws a room's objects by their marks, as render_map_sections does: all but Pioneer 2's and the
// lobby's, which draw every object of a room drawn.
bool rooms_by_marks() {
    switch (get_current_floor_area()) {
    case AREA_PIONEER2_EP1:
    case AREA_LOBBY:
    case AREA_PIONEER2_EP2:
        return false;
    default:
        return true;
    }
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

// Keeps for the drawing what the cull of `mode` (0 or 2) hid behind the eye within `far` across the ground that lies
// near the view (preburst_distance_nearness): marks a room's object that may show, and lists what lies only within the
// reach and, while shadows or added lights are drawn, the sections and rooms near it (unseen_parts). A room's objects
// only in a room drawn whose objects are drawn by their marks.
void keep_near(TScene *scene, s32 mode, f32 far) {
    unseen_count = 0;
    const bool lit = preburst_distance_lit(scene) != 0;
    SceneMaterialSection *sec = scene_material_root->sections;
    const bool by_marks = rooms_by_marks();
    for (s32 i = 0; i < scene_material_root->count && by_marks; i++, sec++) {
        if ((sec->flags & (0x80000 | 0x10000)) != (0x80000 | 0x10000)) {
            continue;
        }
        SceneMaterialStatic *object = sec->objects;
        for (s32 k = 0; k < sec->count; k++, object++) {
            if (object->node != NULL && !(object->flags & 0x10000)) {
                keep_part(near_node(scene, resolve_indirect_node_record(scene, object)), sec, &object->flags);
            }
        }
        SceneMaterialAnimated *anim = sec->animated;
        for (s32 k = 0; k < sec->animatedCount; k++, anim++) {
            if (anim->node != NULL && !(anim->flags & 0x10000)) {
                keep_part(near_node(scene, resolve_indirect_object_record(scene, anim)), sec, &anim->flags);
            }
        }
    }
    if (!lit) {
        return;
    }
    s32 listed = 0;
    const s16 *ids = mode == 2 ? listed_rooms(&listed) : NULL;
    const auto keep = [&](SceneMaterialSection *section) {
        if (section == NULL || (section->flags & (0x10000 | 0x80000)) ||
            xz_distance_squared(&section->position, &camera_ctrl_instance->pos) >= far * far) {
            return;
        }
        const int near = near_view(scene, &section->position.x, section->radius) != 0 ? 2 : 0;
        if (keep_part(near, NULL, &section->flags) && ids == NULL) {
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

// Draws what keep_near listed for the reach alone, unseen: only those sections, and of a room only those objects.
void draw_unseen(TScene *scene) {
    if (unseen_count == 0) {
        return;
    }
    for (s32 i = 0; i < scene_material_root->count; i++) {
        scene_material_root->sections[i].flags &= ~0x10000;
    }
    // A room's listed objects lie together: its objects drawn already are left out once.
    SceneMaterialSection *cleared = NULL;
    for (s32 j = 0; j < unseen_count; j++) {
        SceneMaterialSection *room = unseen_parts[j].room;
        if (room == NULL || room == cleared) {
            continue;
        }
        for (s32 k = 0; k < room->count; k++) {
            room->objects[k].flags &= ~0x10000;
        }
        for (s32 k = 0; k < room->animatedCount; k++) {
            room->animated[k].flags &= ~0x10000;
        }
        cleared = room;
    }
    for (s32 j = 0; j < unseen_count; j++) {
        *unseen_parts[j].flags |= 0x10000;
        if (unseen_parts[j].room != NULL) {
            unseen_parts[j].room->flags |= 0x10000;
        }
    }
    preburst_distance_unseen(1);
    scene->render_map_sections();
    preburst_distance_unseen(0);
    unseen_count = 0;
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
            if (reaches) {
                draw_unseen(this);
            }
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
