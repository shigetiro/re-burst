// sonar-override: psov3 .text:0x80100A40 enhancement
// The game's test of whether a point is in view, as the items on the floor (TItem::is_in_view) and the mags draw by
// it, with its depth test asking the draw distance's seam (seam/preburst_seam.h, The draw distance), as
// override/TObjBase_update_object_view_visibility.cpp's: past `range` a point inside an object being drawn for the
// drawing that sonar.video.draw_distance reaches is not hidden. With the setting at its default the seam answers 0
// and every line is the game's. Nothing in the decompilation retires it: the hook is the port's enhancement.
#include "preburst_seam.h"

s32 is_point_on_screen(const Vec *pos, f32 range, f32 radius) {
    Vec view;
    f32 screen[2];
    transform_point_by_current_matrix(&pos->x, &view);
    if (view.z > 0.0f) {
        return 0;
    }
    if (view.z < -range && !preburst_distance_within(pos, -view.z, range, 0)) {
        return 0;
    }
    if (view.x < 0.0f) {
        view.x = camera_right.x * radius + pos->x;
        view.y = camera_right.y * radius + pos->y;
        view.z = camera_right.z * radius + pos->z;
        project_world_to_screen(0, &view, screen);
        if (screen[0] < 0.0f) {
            return 0;
        }
    } else {
        view.x = pos->x - camera_right.x * radius;
        view.y = pos->y - camera_right.y * radius;
        view.z = pos->z - camera_right.z * radius;
        project_world_to_screen(0, &view, screen);
        if (screen[0] > 640.0f) {
            return 0;
        }
    }
    return 1;
}
