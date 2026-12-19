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
// (is_in_view_depth) by its centre where its drawing lies near enough to the view to show in it, light it or cast a
// shadow into it (preburst_distance_nearness). While shadows or added lights are drawn (preburst_distance_lit), it also
// keeps of what the cull hides beside or behind the eye within the radius, a section (mode 0, and mode 2 where the
// camera stands in no listed room and the game falls back to mode 0), a room the camera's room lists or a section that
// is no room (mode 2, check_object_in_view_cone), each object whose drawing lies near enough to light or shade the
// view: its shadow cast along the key light's way may fall into it, or its light reach it. A room's object that may
// show in the wider display's view (preburst_distance_nearness 1; a bush at its side came and went as the Forest's
// camera turned) is drawn with what the cull keeps; the rest are drawn apart after it, each with its section's or
// room's other objects left out, marked unseen (preburst_distance_unseen), so that sonarlib draws them only into the
// shadows and the lights. What only the lights' reach keeps is drawn for its light alone, one at a time, and what gave
// no light is left out until its next try (preburst_distance_dark): the most of it is prelit ground. An object's
// drawing is found by its models' spheres (SceneModel's centre and radius) placed by its nodes as the draw places them,
// learned once for each section; an animated object, or one whose spheres are not known, by its section's sphere. The
// culls hide a section or a room within the radius only by its centre, behind the eye or outside a cone about the view,
// as the console does at every width: drawn in the view, the ones whose sphere meets it changed no picture of the
// Forest and added 8 in 100 to the view's draws.
// No class fix exists for it below this function: the root's radius is the far value of every cull, read from the scene
// file in each, and this is where the culls are chosen; scaling it here for the drawing is one hook for both modes, and
// the marks the culls leave are where what they hid behind the eye is found again.
// With the settings at their defaults (the game's draw distance, widescreen off, no shadows or added lights) the seam
// answers 1 and 0 and every line is the game's. Nothing in the decompilation retires it: the hook is the port's
// enhancement.
#include "preburst_seam.h"

#if !defined(__DREAMCAST__)
// The room visibility table update_room_visibility_from_camera reads (TScene.cpp's, loaded with the floor).
extern void *floor_bin_buffer;
// The matrix a node tree's walk saves for its nodes that take its rotation (ModelDrawContext.c's).
extern "C" GC_Mtx node_saved_matrix;

namespace {

// A drawing's bounding sphere in the world. A radius of 0: it draws nothing; below 0: not known.
struct Bound {
    f32 at[3];
    f32 radius;
};

// The bounds of a section's static objects, learned for the objects, count and place it had then.
struct SectionBounds {
    const SceneMaterialStatic *objects;
    s32 count;
    f32 x, z;
    s32 first;   // its first object's bound in `bounds`; below 0 where they did not fit
    Bound all;   // the union of the ones known; a radius below 0 where none is
    bool partly; // some object's is not known
};

// Bounds for this many sections and objects: a section past them, or whose objects do not fit, is kept by its sphere.
constexpr s32 bound_sections = 1024;
constexpr s32 bound_max = 16384;
Bound bounds[bound_max];
SectionBounds section_bounds[bound_sections];
s32 bounds_used;
// The map the bounds are for, and its area; another empties them.
const void *bounds_root;
const void *bounds_sections;
s32 bounds_count = -1;
s32 bounds_area = -1;

f32 square_root(f32 value) {
    // The port's own measure of a drawing's place, not the console's: the host's square root.
    return __builtin_sqrtf(value);
}

// Grows `into` to hold the sphere at `at` of `radius`.
void grow(Bound &into, const f32 *at, f32 radius) {
    if (into.radius < 0.0f) {
        into = {{at[0], at[1], at[2]}, radius};
        return;
    }
    const f32 d[3] = {at[0] - into.at[0], at[1] - into.at[1], at[2] - into.at[2]};
    const f32 apart = square_root(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (apart + radius <= into.radius) {
        return;
    }
    if (apart + into.radius <= radius) {
        into = {{at[0], at[1], at[2]}, radius};
        return;
    }
    // apart is above 0 here, or one sphere would hold the other.
    const f32 grown = (apart + into.radius + radius) * 0.5f;
    const f32 step = (grown - into.radius) / apart;
    for (s32 k = 0; k < 3; k++) {
        into.at[k] += d[k] * step;
    }
    into.radius = grown * 1.0001f;
}

// The node tree's walk (learn): the spheres of its models, placed by the walk's matrix, and whether each was known.
Bound walked;
bool walked_known;

s32 walk_model(void *model) {
    if (model == NULL) {
        return 0;
    }
    const SceneModel *scene_model = static_cast<const SceneModel *>(model);
    const f32 radius = scene_model->radius;
    const f32 *center = scene_model->center;
    if (!(radius >= 0.0f && radius < 1.0e6f) || !(center[0] > -1.0e7f && center[0] < 1.0e7f) ||
        !(center[1] > -1.0e7f && center[1] < 1.0e7f) || !(center[2] > -1.0e7f && center[2] < 1.0e7f)) {
        walked_known = false;
        return 0;
    }
    GC_Mtx m;
    get_current_matrix(&m);
    f32 at[3];
    f32 scale = 0.0f;
    for (s32 k = 0; k < 3; k++) {
        at[k] = m[k][0] * center[0] + m[k][1] * center[1] + m[k][2] * center[2] + m[k][3];
        const f32 column = m[0][k] * m[0][k] + m[1][k] * m[1][k] + m[2][k] * m[2][k];
        scale = column > scale ? column : scale;
    }
    grow(walked, at, radius * square_root(scale));
    return 0;
}

// Learns the bounds of a section's static objects: each one's models' spheres placed by its nodes as
// render_static_map_section's draw places them (a room's in the world, another section's by its place and angles).
void learn(TScene *scene, SceneMaterialSection *section, SectionBounds &known) {
    known.objects = section->objects;
    known.count = section->count;
    known.x = section->position.x;
    known.z = section->position.z;
    known.all = {{0.0f, 0.0f, 0.0f}, -1.0f};
    known.partly = false;
    if (section->count < 0 || section->count > bound_max - bounds_used) {
        known.first = -1;
        return;
    }
    known.first = bounds_used;
    bounds_used += section->count;
    GC_Mtx saved;
    for (s32 k = 0; k < 3; k++) {
        for (s32 j = 0; j < 4; j++) {
            saved[k][j] = node_saved_matrix[k][j];
        }
    }
    push_matrix_from(identity_matrix);
    if (!(section->flags & 0x80000)) {
        post_translate_matrix(&section->position.x);
        rotate_matrix_by_node_angles(section->angles, 1);
    }
    SceneMaterialStatic *object = section->objects;
    for (s32 i = 0; i < section->count; i++, object++) {
        Bound &bound = bounds[known.first + i];
        NJS_OBJECT *node = object->node != NULL ? resolve_indirect_node_record(scene, object) : NULL;
        walked = {{0.0f, 0.0f, 0.0f}, -1.0f};
        walked_known = true;
        if (node != NULL) {
            traverse_model_node_tree(node, walk_model);
        }
        if (!walked_known) {
            bound = {{0.0f, 0.0f, 0.0f}, -1.0f};
            known.partly = true;
        } else if (walked.radius < 0.0f) {
            bound = {{0.0f, 0.0f, 0.0f}, 0.0f};
        } else {
            bound = walked;
            grow(known.all, bound.at, bound.radius);
        }
    }
    pop_matrix();
    for (s32 k = 0; k < 3; k++) {
        for (s32 j = 0; j < 4; j++) {
            node_saved_matrix[k][j] = saved[k][j];
        }
    }
}

// The bounds of a section's static objects, learned the first time it is asked or when its objects changed; NULL past
// bound_sections. Another map, or another area, empties them, and forgets what gave no light too: both are known by
// the scene file's addresses, which another map's file may reuse.
SectionBounds *bounds_of(TScene *scene, SceneMaterialSection *section) {
    const s32 index = static_cast<s32>(section - scene_material_root->sections);
    if (index < 0 || index >= bound_sections) {
        return NULL;
    }
    SectionBounds &known = section_bounds[index];
    if (known.objects != section->objects || known.count != section->count || known.x != section->position.x ||
        known.z != section->position.z) {
        learn(scene, section, known);
    }
    return &known;
}

void forget_bounds() {
    for (s32 i = 0; i < bound_sections; i++) {
        section_bounds[i].objects = NULL;
        section_bounds[i].count = -1;
    }
    bounds_used = 0;
}

// What keep_near kept for the reach alone, to draw apart: an object's flags and the section or room whose draw takes
// it, and the mark its draws take (preburst_distance_unseen: 1 unseen, 2 for their light alone). Past unseen_max a
// thing is left out.
struct UnseenPart {
    SceneMaterialSection *section;
    u32 *flags;
    s32 mark;
};
constexpr s32 unseen_max = 4096;
UnseenPart unseen_parts[unseen_max];
s32 unseen_count;

// Keeps an object the cull hid by its nearness (preburst_distance_nearness): what may show is marked for the draw, the
// rest listed to draw apart, unless it lies only within the lights' reach and gave no light when last tried
// (preburst_distance_dark, by its flags). Whether it was kept.
bool keep_part(int nearness, SceneMaterialSection *section, u32 *flags) {
    if (nearness == 1) {
        *flags |= 0x10000;
        return true;
    }
    if (nearness == 0 || unseen_count == unseen_max || (nearness == 3 && preburst_distance_dark(flags))) {
        return false;
    }
    unseen_parts[unseen_count++] = {section, flags, nearness - 1};
    return true;
}

// How near the drawing finds a thing at `at` in the world the cull hid, by its sphere about the place the game's
// current matrix (the camera's, as the culls take it) puts it in the eye's space (preburst_distance_nearness).
int near_view(TScene *scene, const f32 *at, f32 radius) {
    Vec world = {at[0], at[1], at[2]};
    Vec view;
    matrix_mult_vec(NULL, &world, &view);
    return preburst_distance_nearness(scene, &view.x, radius);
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

// Whether an object is one keep_near may draw apart: an indirect-texture object (flag 0x200) is left out, as its draw
// queues an effect drawn in the view (0x400) or plays the reflection's particles (0x80), and a water or glass surface
// gives no shadow.
bool apart(u32 flags) { return !(flags & 0x200); }

// Whether a room's object's node lies behind the eye, as is_in_view_depth hides it, and where in the eye's space.
bool behind_eye(NJS_OBJECT *node, Vec *view) {
    if (node == NULL || node->model == NULL) {
        return false;
    }
    matrix_mult_vec(NULL, (Vec *)node->pos, view);
    return view->z > 0.0f;
}

// Keeps of a room update_room_object_visibility marked the objects it hid behind the eye by their node's place
// (is_node_visible) that lie near the view, by their drawing's sphere where it is known, else by their node's.
void keep_room(TScene *scene, SceneMaterialSection *room) {
    SectionBounds *known = bounds_of(scene, room);
    SceneMaterialStatic *object = room->objects;
    Vec view;
    for (s32 k = 0; k < room->count; k++, object++) {
        if (object->node == NULL || (object->flags & 0x10000)) {
            continue;
        }
        NJS_OBJECT *node = resolve_indirect_node_record(scene, object);
        if (!behind_eye(node, &view)) {
            continue;
        }
        const Bound *bound = known != NULL && known->first >= 0 ? &bounds[known->first + k] : NULL;
        int near;
        if (bound == NULL || bound->radius < 0.0f) {
            near = preburst_distance_nearness(scene, &view.x, static_cast<SceneModel *>(node->model)->radius);
        } else if (bound->radius > 0.0f) {
            near = near_view(scene, bound->at, bound->radius);
        } else {
            near = 0;
        }
        keep_part(near == 1 || apart(object->flags) ? near : 0, room, &object->flags);
    }
    SceneMaterialAnimated *anim = room->animated;
    for (s32 k = 0; k < room->animatedCount; k++, anim++) {
        if (anim->node == NULL || (anim->flags & 0x10000)) {
            continue;
        }
        NJS_OBJECT *node = resolve_indirect_object_record(scene, anim);
        if (!behind_eye(node, &view)) {
            continue;
        }
        const int near = preburst_distance_nearness(scene, &view.x, static_cast<SceneModel *>(node->model)->radius);
        keep_part(near == 1 || apart(anim->flags) ? near : 0, room, &anim->flags);
    }
}

// Saved flags for sections and objects rescued onto the visible screen by keep_section, restored right after
// render_map_sections() so the game's own cull state is untouched.
constexpr s32 rescued_max = 8192;
u32 *rescued_at[rescued_max];
u32 rescued_word[rescued_max];
s32 rescued_count;

void save_rescued(u32 *word) {
    if (rescued_count < rescued_max) {
        rescued_at[rescued_count] = word;
        rescued_word[rescued_count++] = *word;
    }
}

void restore_rescued() {
    while (rescued_count > 0) {
        rescued_count--;
        *rescued_at[rescued_count] = rescued_word[rescued_count];
    }
}

// Keeps of a section the cull hid the objects that lie near the view: what visibly enters the display frustum
// (near == 1, which preburst_distance_nearness answers only on a wider display or under extended draw distance) is
// drawn on screen, and what lies only in shadow/light reach (near == 2 or 3) is listed for draw_unseen.
bool keep_section(TScene *scene, SceneMaterialSection *section) {
    SectionBounds *known = bounds_of(scene, section);
    const bool bounded = known != NULL && known->first >= 0;
    // The section's sphere, asked once and only for what has no bound of its own.
    int whole = -1;
    const auto section_near = [&]() {
        if (whole < 0) {
            whole = near_view(scene, &section->position.x, section->radius);
        }
        return whole;
    };
    // Nothing of it is near where neither the union of its objects' spheres nor, for the rest, its own sphere is.
    const bool by_union = bounded && known->all.radius >= 0.0f && near_view(scene, known->all.at, known->all.radius);
    const bool rest = !bounded || known->partly || section->animatedCount > 0;
    if (!by_union && !(rest && section_near() != 0)) {
        return false;
    }
    bool kept = false;
    bool shown = false;
    SceneMaterialStatic *object = section->objects;
    for (s32 k = 0; k < section->count; k++, object++) {
        if (object->node == NULL) {
            continue;
        }
        int near;
        if (!bounded || bounds[known->first + k].radius < 0.0f) {
            near = section_near();
        } else if (by_union && bounds[known->first + k].radius > 0.0f) {
            near = near_view(scene, bounds[known->first + k].at, bounds[known->first + k].radius);
        } else {
            near = 0;
        }
        if (near != 1 && !apart(object->flags)) {
            continue;
        }
        if (near == 1) {
            if (!(object->flags & 0x10000)) {
                save_rescued(&object->flags);
            }
            shown = true;
        }
        kept = keep_part(near, section, &object->flags) || kept;
    }
    SceneMaterialAnimated *anim = section->animated;
    for (s32 k = 0; k < section->animatedCount; k++, anim++) {
        if (anim->node != NULL) {
            const int near = section_near();
            if (near != 1 && !apart(anim->flags)) {
                continue;
            }
            if (near == 1) {
                if (!(anim->flags & 0x10000)) {
                    save_rescued(&anim->flags);
                }
                shown = true;
            }
            kept = keep_part(near, section, &anim->flags) || kept;
        }
    }
    if (shown) {
        save_rescued(&section->flags);
        section->flags |= (section->flags & 0x80000) ? 0x10000 : (0x10000 | 0x100000);
    }
    return kept;
}

bool connected_sec[bound_sections];
bool connected_all = true;

// Marks the connected cluster of non-room sections around the camera so extended draw_distance and keep_near never
// merge disjoint warp-only sub-maps packed into the same SceneMaterialRoot across wide void gaps (such as Episode II
// Pioneer 2, Principal's Office, and Natasha's Lab in map_labo00_00).
void build_connected_sections(f32 root_radius) {
    if (scene_material_root == NULL || camera_ctrl_instance == NULL || scene_material_root->count <= 1 ||
        scene_material_root->count > bound_sections || !(root_radius > 0.0f)) {
        connected_all = true;
        return;
    }
    const s32 count = scene_material_root->count;
    SceneMaterialSection *secs = scene_material_root->sections;
    s32 queue[bound_sections];
    s32 head = 0, tail = 0;
    s32 non_room_count = 0;
    s32 nearest = -1;
    f32 nearest_d2 = 1.0e30f;
    for (s32 i = 0; i < count; i++) {
        connected_sec[i] = false;
        if (secs[i].flags & 0x80000) {
            connected_sec[i] = true;
            continue;
        }
        non_room_count++;
        const f32 d2 = xz_distance_squared(&secs[i].position, &camera_ctrl_instance->pos);
        const f32 reach = root_radius + (secs[i].radius > 0.0f ? secs[i].radius : 0.0f);
        if (d2 <= reach * reach) {
            connected_sec[i] = true;
            queue[tail++] = i;
        } else if (d2 < nearest_d2) {
            nearest_d2 = d2;
            nearest = i;
        }
    }
    if (non_room_count <= 1) {
        connected_all = true;
        return;
    }
    if (tail == 0 && nearest >= 0) {
        connected_sec[nearest] = true;
        queue[tail++] = nearest;
    }
    while (head < tail) {
        const s32 a = queue[head++];
        const f32 ra = secs[a].radius > 0.0f ? secs[a].radius : 0.0f;
        for (s32 b = 0; b < count; b++) {
            if (connected_sec[b]) {
                continue;
            }
            const f32 rb = secs[b].radius > 0.0f ? secs[b].radius : 0.0f;
            const f32 link = root_radius + ra + rb;
            if (xz_distance_squared(&secs[a].position, &secs[b].position) <= link * link) {
                connected_sec[b] = true;
                queue[tail++] = b;
            }
        }
    }
    connected_all = (tail == non_room_count);
}

bool section_connected(const SceneMaterialSection *section) {
    if (connected_all || section == NULL || (section->flags & 0x80000)) {
        return true;
    }
    const s32 idx = static_cast<s32>(section - scene_material_root->sections);
    return idx < 0 || idx >= bound_sections || connected_sec[idx];
}

void mask_disconnected_sections(TScene *scene) {
    if (connected_all || scene_material_root == NULL) {
        return;
    }
    for (s32 i = 0; i < scene_material_root->count && i < bound_sections; i++) {
        if (!connected_sec[i] && (scene_material_root->sections[i].flags & 0x10000)) {
            scene_material_root->sections[i].flags &= ~0x10000;
            if (scene->visible_section_count > 0) {
                scene->visible_section_count--;
            }
        }
    }
}

// Keeps for the drawing what the cull of `mode` (0, 1 or 2) hid behind the eye, outside the 4:3 view cone, or outside
// the console's room visibility list within `far` across the ground that lies near the view (preburst_distance_nearness).
void keep_near(TScene *scene, s32 mode, f32 far, f32 factor) {
    unseen_count = 0;
    rescued_count = 0;
    if (bounds_root != scene_material_root || bounds_sections != scene_material_root->sections ||
        bounds_count != scene_material_root->count || bounds_area != get_current_floor_area()) {
        forget_bounds();
        preburst_distance_forget_dark();
        bounds_root = scene_material_root;
        bounds_sections = scene_material_root->sections;
        bounds_count = scene_material_root->count;
        bounds_area = get_current_floor_area();
    }
    const bool lit = preburst_distance_lit(scene) != 0;
    const bool reaches = preburst_distance_reaches(scene) != 0;
    SceneMaterialSection *sec = scene_material_root->sections;
    if (rooms_by_marks()) {
        for (s32 i = 0; i < scene_material_root->count; i++, sec++) {
            if ((sec->flags & (0x80000 | 0x10000)) == (0x80000 | 0x10000)) {
                keep_room(scene, sec);
            }
        }
    }
    if (!lit && !reaches) {
        return;
    }
    s32 listed = 0;
    const s16 *ids = (mode == 2 && !(factor > 1.0f)) ? listed_rooms(&listed) : NULL;
    const auto keep = [&](SceneMaterialSection *section) {
        if (section == NULL || !section_connected(section) || (section->flags & 0x10000) ||
            (!(factor > 1.0f) && (section->flags & 0x80000)) ||
            xz_distance_squared(&section->position, &camera_ctrl_instance->pos) >= far * far) {
            return;
        }
        if (keep_section(scene, section) && ids == NULL) {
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

// The words draw_unseen changes, to put back: a part's section's or room's flags and every one of its objects'.
constexpr s32 kept_max = 32768;
u32 *kept_at[kept_max];
u32 kept_word[kept_max];
s32 kept_count;

void put_aside(u32 *word) {
    kept_at[kept_count] = word;
    kept_word[kept_count++] = *word;
}

// Marks a listed part, and its section or room, for render_map_sections alone (0x10000; a section that is no room takes
// its marked objects alone with 0x100000, as cull_sections' sections do), or clears them.
void flag_part(const UnseenPart &part, bool on) {
    if (on) {
        *part.flags |= 0x10000;
        part.section->flags |= (part.section->flags & 0x80000) ? 0x10000 : 0x10000 | 0x100000;
    } else {
        *part.flags &= ~0x10000;
        part.section->flags &= ~0x10000;
    }
}

// Draws what keep_near listed for the reach alone, unseen: of each section or room only its listed objects.
void draw_unseen(TScene *scene) {
    if (unseen_count == 0) {
        return;
    }
    for (s32 i = 0; i < scene_material_root->count; i++) {
        scene_material_root->sections[i].flags &= ~0x10000;
    }
    // A section's listed objects lie together: its words are put aside once, and its objects' marks cleared, so that
    // its objects drawn already, or marked by another cull, are left out. Where they do not fit, its parts are left
    // out.
    kept_count = 0;
    SceneMaterialSection *cleared = NULL;
    bool fits = false;
    for (s32 j = 0; j < unseen_count; j++) {
        SceneMaterialSection *section = unseen_parts[j].section;
        if (section != cleared) {
            cleared = section;
            fits = kept_count + 1 + section->count + section->animatedCount <= kept_max;
            if (fits) {
                put_aside(&section->flags);
                for (s32 k = 0; k < section->count; k++) {
                    put_aside(&section->objects[k].flags);
                    section->objects[k].flags &= ~0x10000;
                }
                for (s32 k = 0; k < section->animatedCount; k++) {
                    put_aside(&section->animated[k].flags);
                    section->animated[k].flags &= ~0x10000;
                }
            }
        }
        if (!fits) {
            unseen_parts[j].mark = 0;
        }
    }
    // What may shade the view, together.
    bool shading = false;
    for (s32 j = 0; j < unseen_count; j++) {
        if (unseen_parts[j].mark == 1) {
            flag_part(unseen_parts[j], true);
            shading = true;
        }
    }
    if (shading) {
        preburst_distance_unseen(1);
        scene->render_map_sections();
        preburst_distance_unseen(0);
        for (s32 j = 0; j < unseen_count; j++) {
            if (unseen_parts[j].mark == 1) {
                flag_part(unseen_parts[j], false);
            }
        }
    }
    // What may only light it, one at a time, so that what gives no light is found and left out until its next try
    // (preburst_distance_tried): the most of it is the map's prelit ground, walls and trees, which give none.
    for (s32 j = 0; j < unseen_count; j++) {
        if (unseen_parts[j].mark != 2) {
            continue;
        }
        flag_part(unseen_parts[j], true);
        preburst_distance_unseen(2);
        const uint32_t before = preburst_distance_light_draws();
        scene->render_map_sections();
        preburst_distance_tried(unseen_parts[j].flags, preburst_distance_light_draws() > before);
        preburst_distance_unseen(0);
        flag_part(unseen_parts[j], false);
    }
    while (kept_count > 0) {
        kept_count--;
        *kept_at[kept_count] = kept_word[kept_count];
    }
    unseen_count = 0;
}

} // namespace
#endif // !__DREAMCAST__

void TScene::render() {
    static void (TScene::*tbl[4])() = {
        &TScene::cull_sections_within_map_radius,
        &TScene::cull_sections,
        &TScene::update_room_visibility_from_camera,
        &TScene::update_records_in_range,
    };
    s32 i;

    if (floor_scene_ready_flag != 0 && scene_material_root != NULL) {
#if defined(__DREAMCAST__)
        if (TMainTask::get_render_pass() == 0) {
            for (i = 0; i < scene_material_root->count; i++) {
                scene_material_root->sections[i].flags &= ~0x10000;
            }
            (this->*tbl[get_cull_mode()])();
        }
        render_map_sections();
#else
        const f32 factor = preburst_distance_factor(this);
        const int reaches = preburst_distance_reaches(this);
        s32 drawing = -1;
        if ((factor != 1.0f || reaches) && scene_material_root->radius > 0.0f) {
            drawing = get_cull_mode();
            if (drawing != 0 && drawing != 1 && drawing != 2) {
                drawing = -1;
            }
        }
        if (drawing >= 0) {
            const f32 radius = scene_material_root->radius;
            build_connected_sections(radius);
            for (i = 0; i < scene_material_root->count; i++) {
                scene_material_root->sections[i].flags &= ~0x10000;
            }
            scene_material_root->radius = radius * factor;
            (this->*tbl[drawing])();
            scene_material_root->radius = radius;
            mask_disconnected_sections(this);
            if (reaches || factor > 1.0f) {
                keep_near(this, drawing, radius * factor, factor);
            }
            render_map_sections();
            restore_rescued();
            if (reaches || factor > 1.0f) {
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
#endif
        set_material_alpha_compare_reference(0xBF);
    }
}
