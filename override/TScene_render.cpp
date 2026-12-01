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
// No class fix exists for it below this function: the root's radius is the far value of every cull, read from the scene
// file in each, and this is where the culls are chosen; scaling it here for the drawing is one hook for both modes.
// With the setting at its default the seam answers 1 and every line is the game's. Nothing in the decompilation
// retires it: the hook is the port's enhancement.
#include "preburst_seam.h"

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
        s32 drawing = -1;
        if (factor != 1.0f && scene_material_root->radius > 0.0f) {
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
