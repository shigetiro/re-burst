// sonar-override: psov3 .text:0x8018BEE4 enhancement
// TObjContainerIdo's own test of whether it is in view (TObjBase's virtual), with its depth test asking the draw
// distance's seam (seam/preburst_seam.h, The draw distance): past far_depth in front of the camera it is hidden, the
// game's result, unless it is being drawn for the drawing and sonar.video.draw_distance reaches it
// (preburst_distance_within), when the screen's edges decide as for any other. Its tests of the screen's left and
// right edges ask the seam too: past an edge of the game's 4:3 screen it is not hidden while drawn for the drawing
// where the wider display still shows it (preburst_distance_on_screen). Past an edge, or behind the eye, it is not
// hidden while drawn for the drawing where its sphere lies near enough to the display's view to show in it, light it
// or cast a shadow into it (preburst_distance_near). Its run_task asks the same test for the game's
// effects: outside the drawing the seam answers 0, so the game keeps its own result.
// No class fix exists for it: the depth test is open-coded here, as in each class's own copy, and the matrix
// helper and the camera it reads also serve the geometry and the near tests, so no shared callee carries the far
// limit; the class's one decision is the seam's.
// With the settings at their defaults (the game's draw distance, widescreen off, no shadows or added lights) the seam
// answers 0 and every line is the game's. Nothing in the decompilation retires it: the hook is the port's enhancement.
#include "preburst_seam.h"

s32 TObjContainerIdo::update_object_view_visibility(f32 far_depth, f32 radius) {
    Vec p;
    f32 out[2];
    matrix_mult_vec(0, &home_position, &p);
    if (xyz_distance_squared(&position, &camera_ctrl_instance->pos) < radius * radius) {
        return 1;
    }
    const Vec centre = p;
    if (__fmadds(radius, 0.5f, p.z) > 0.0f) {
        if (!preburst_distance_near(this, &centre.x, radius)) {
            return 0;
        }
        preburst_distance_differs();
        return 1;
    }
    if (p.z < -far_depth && !preburst_distance_within(this, -p.z, far_depth, 0)) {
        return 0;
    }
    if (p.x < 0.0f) {
        p.x = __fmadds(camera_right.x, radius, position.x);
        p.y = __fmadds(camera_right.y, radius, position.y);
        p.z = __fmadds(camera_right.z, radius, position.z);
        project_world_to_screen(0, &p, out);
        if (out[0] < 0.0f && !preburst_distance_on_screen(this, out[0], 0.0f, 6.4e+02f)) {
            if (!preburst_distance_near(this, &centre.x, radius)) {
                return 0;
            }
            preburst_distance_differs();
        }
    } else {
        p.x = __fnmsubs(camera_right.x, radius, position.x);
        p.y = __fnmsubs(camera_right.y, radius, position.y);
        p.z = __fnmsubs(camera_right.z, radius, position.z);
        project_world_to_screen(0, &p, out);
        if (out[0] > 640.0f && !preburst_distance_on_screen(this, out[0], 0.0f, 640.0f)) {
            if (!preburst_distance_near(this, &centre.x, radius)) {
                return 0;
            }
            preburst_distance_differs();
        }
    }
    return 1;
}
