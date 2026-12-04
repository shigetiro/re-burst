// sonar-override: psov3 .text:0x8017F6C0 enhancement
// The camera object's own test of whether it is in view (TObjBase's virtual, which its draw calls), with its depth
// test asking the draw distance's seam (seam/preburst_seam.h, The draw distance): past `radius` in front of the camera
// it is hidden, the game's result, unless it is being drawn for the drawing and sonar.video.draw_distance reaches it
// (preburst_distance_within), when the screen's edges decide as for any other. Its tests of the screen's left and
// right edges ask the seam too: past an edge of the game's 4:3 screen it is not hidden while drawn for the drawing
// where the wider display still shows it (preburst_distance_on_screen), or where its sphere, `depth` about it, lies
// near enough to the display's view to show in it, light it or cast a shadow into it (preburst_distance_near).
// Outside the drawing the seam answers 0.
// No class fix exists for it: the depth test is open-coded here, as in each class's own copy, and the matrix
// helper and the camera it reads also serve the geometry and the near tests, so no shared callee carries the far
// limit; the class's one decision is the seam's.
// With the settings at their defaults (the game's draw distance, widescreen off, no shadows or added lights) the seam
// answers 0 and every line is the game's. Nothing in the decompilation retires it: the hook is the port's enhancement.
#include "preburst_seam.h"

s32 TObjCamera::update_object_view_visibility(f32 radius, f32 depth) {
    Vec v;
    f32 screen[2];
    matrix_mult_vec(0, &position, &v);
    const Vec centre = v;
    if (v.z < -radius && !preburst_distance_within(this, -v.z, radius, 0)) {
        return 0;
    }
    if (v.x < 0.0f) {
        v.x = __fnmsubs(camera_right.x, depth, position.x);
        v.y = __fmadds(camera_right.y, depth, position.y);
        v.z = __fmadds(camera_right.z, depth, position.z);
        project_world_to_screen(0, &v, screen);
        if (screen[0] < 0.0f && !preburst_distance_on_screen(this, screen[0], 0.0f, 640.0f)) {
            if (!preburst_distance_near(this, &centre.x, depth)) {
                return 0;
            }
            preburst_distance_differs();
        }
    } else {
        v.x = __fmadds(camera_right.x, depth, position.x);
        v.y = __fnmsubs(camera_right.y, depth, position.y);
        v.z = __fnmsubs(camera_right.z, depth, position.z);
        project_world_to_screen(0, &v, screen);
        if (screen[0] > 640.0f && !preburst_distance_on_screen(this, screen[0], 0.0f, 640.0f)) {
            if (!preburst_distance_near(this, &centre.x, depth)) {
                return 0;
            }
            preburst_distance_differs();
        }
    }
    return 1;
}
