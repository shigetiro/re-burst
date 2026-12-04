// sonar-override: psov3 .text:0x80191874 enhancement
// The bridges' own test of whether one is in view (TObjBase's virtual, in four classes' tables), with its depth test
// asking the draw distance's seam (seam/preburst_seam.h, The draw distance): past `depth` in front of the camera a
// bridge is hidden, the game's result, unless it is being drawn for the drawing and sonar.video.draw_distance reaches
// it (preburst_distance_within), when the screen's edges decide as for any other. Its tests of the screen's left and
// right edges ask the seam too: past an edge of the game's 4:3 screen a bridge is not hidden while drawn for the
// drawing where the wider display still shows it (preburst_distance_on_screen). Past an edge, or behind the eye, a
// bridge is not hidden while drawn for the drawing where its sphere lies near enough to the display's view to show in
// it, light it or cast a shadow into it (preburst_distance_near). The stored visibility the drawing
// writes is put back with the rest of the block when the seam reruns the game's draw.
// No class fix exists for it: the depth test is open-coded here, as in each class's own copy, and the matrix
// helper and the camera it reads also serve the geometry and the near tests, so no shared callee carries the far
// limit; the class's one decision is the seam's.
// With the settings at their defaults (the game's draw distance, widescreen off, no shadows or added lights) the seam
// answers 0 and every line is the game's. Nothing in the decompilation retires it: the hook is the port's enhancement.
#include "preburst_seam.h"

s32 TObjHashiBase::update_object_view_visibility(f32 depth, f32 radius) {
    f32 screen[2];
    Vec view;
    if (TMainTask::get_render_pass() == 1) {
        return visibility;
    }
    if (xz_distance_squared((const Vec *)&camera_ctrl_instance->pos.x, &position) < (radius * radius)) {
        visibility = 1;
        return 1;
    }
    matrix_mult_vec(NULL, &position, &view);
    const Vec centre = view;
    if (view.z > hashi_zero) {
        if (!preburst_distance_near(this, &centre.x, radius)) {
            visibility = 0;
            return 0;
        }
        preburst_distance_differs();
        visibility = 1;
        return 1;
    }
    if (view.z < -depth && !preburst_distance_within(this, -view.z, depth, 0)) {
        visibility = 0;
        return 0;
    }
    if (view.x < hashi_zero) {
        view.x = __fmadds(camera_right.x, radius, position.x);
        view.y = __fmadds(camera_right.y, radius, position.y);
        view.z = __fmadds(camera_right.z, radius, position.z);
        project_world_to_screen(NULL, &view, screen);
        if (screen[0] < hashi_zero && !preburst_distance_on_screen(this, screen[0], hashi_zero, hashi_screen_width)) {
            if (!preburst_distance_near(this, &centre.x, radius)) {
                visibility = 0;
                return 0;
            }
            preburst_distance_differs();
        }
    } else {
        view.x = __fnmsubs(camera_right.x, radius, position.x);
        view.y = __fnmsubs(camera_right.y, radius, position.y);
        view.z = __fnmsubs(camera_right.z, radius, position.z);
        project_world_to_screen(NULL, &view, screen);
        if (screen[0] > hashi_screen_width &&
            !preburst_distance_on_screen(this, screen[0], hashi_zero, hashi_screen_width)) {
            if (!preburst_distance_near(this, &centre.x, radius)) {
                visibility = 0;
                return 0;
            }
            preburst_distance_differs();
        }
    }
    visibility = 1;
    return 1;
}
