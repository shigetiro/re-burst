// sonar-override: psov3 .text:0x80100A40 enhancement
// The game's test of whether a point is in view, as the items on the floor (TItem::is_in_view) and the mags draw by
// it, with its depth test asking the draw distance's seam (seam/preburst_seam.h, The draw distance), as
// override/TObjBase_update_object_view_visibility.cpp's, and its tests of the screen's left and right edges too: past
// `range`, or past an edge of the game's 4:3 screen, a point that sonar.video.draw_distance reaches, or that the wider
// display still shows, is not hidden while an object is drawn for the drawing; nor, past an edge or behind the eye, is
// one whose sphere, `radius` about it, lies near enough to the display's view to show in it, light it or cast a shadow
// into it (preburst_distance_near). The point need not lie in the object drawn (a mag asks at its owner's centre), so
// the seam is asked for the object drawn now (a NULL member); it writes nothing, and only renders call it
// (TItem::update_object_view_visibility from the floor items' draws, TItemMagSub's render), so outside a render the
// seam answers 0. With the settings at their defaults (the game's draw distance, widescreen off, no shadows or added
// lights) the seam answers 0 and every line is the game's. Nothing in the decompilation retires it: the hook is the
// port's enhancement.
#include "preburst_seam.h"

s32 is_point_on_screen(const Vec *pos, f32 range, f32 radius) {
    Vec view;
    f32 screen[2];
    transform_point_by_current_matrix(&pos->x, &view);
    const Vec centre = view;
    if (view.z > 0.0f) {
        if (!preburst_distance_near(nullptr, &centre.x, radius)) {
            return 0;
        }
        preburst_distance_differs();
        return 1;
    }
    if (view.z < -range && !preburst_distance_within(nullptr, -view.z, range, 0)) {
        return 0;
    }
    if (view.x < 0.0f) {
        view.x = __fmadds(camera_right.x, radius, pos->x);
        view.y = __fmadds(camera_right.y, radius, pos->y);
        view.z = __fmadds(camera_right.z, radius, pos->z);
        project_world_to_screen(0, &view, screen);
        if (screen[0] < 0.0f && !preburst_distance_on_screen(nullptr, screen[0], 0.0f, 640.0f)) {
            if (!preburst_distance_near(nullptr, &centre.x, radius)) {
                return 0;
            }
            preburst_distance_differs();
        }
    } else {
        view.x = __fnmsubs(camera_right.x, radius, pos->x);
        view.y = __fnmsubs(camera_right.y, radius, pos->y);
        view.z = __fnmsubs(camera_right.z, radius, pos->z);
        project_world_to_screen(0, &view, screen);
        if (screen[0] > 640.0f && !preburst_distance_on_screen(nullptr, screen[0], 0.0f, 640.0f)) {
            if (!preburst_distance_near(nullptr, &centre.x, radius)) {
                return 0;
            }
            preburst_distance_differs();
        }
    }
    return 1;
}
