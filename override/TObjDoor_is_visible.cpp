// sonar-override: psov3 .text:0x8018EA2C enhancement
// The doors' test of whether one is drawn, with its far test asking the draw distance's seam (seam/preburst_seam.h,
// The draw distance): the game hides a door farther than far_dist from the camera (700 from TObjDoor::render), and
// the drawing draws it as far as sonar.video.draw_distance reaches (preburst_distance_within), when the near
// distance and the screen's edges decide as for any other. Its test of the screen's edges, near_dist beyond the game's
// 4:3 screen, asks the seam too: past them a door drawn for the drawing that the wider display still shows is drawn
// (preburst_distance_on_screen), and so is one whose sphere, near_dist about it, lies near enough to the display's
// view to show in it, light it or cast a shadow into it (preburst_distance_near; the door's place in the eye's space
// is worked out only when the seam may keep it, preburst_distance_reaches).
// No class fix exists for it: the distance test is open-coded here, and the distance helper and the camera's
// position it reads also serve the near hides, fades and detail tests, so no shared callee carries the far limit;
// the class's one decision is the seam's.
// With the settings at their defaults (the game's draw distance, widescreen off, no shadows or added lights) the seam
// answers 0 and every line is the game's. Nothing in the decompilation retires it: the hook is the port's enhancement.
#include "preburst_seam.h"

s32 TObjDoor::is_visible(f32 far_dist, f32 near_dist) {
    f32 screen[2];
    f32 dist = xyz_distance_squared(&this->position, &camera_ctrl_instance->pos);
    if (dist > far_dist * far_dist && !preburst_distance_within(this, dist, far_dist * far_dist, 1)) {
        return 0;
    }
    if (dist < near_dist * near_dist) {
        return 1;
    }
    project_world_to_screen(NULL, &this->position, screen);
    if (-near_dist <= screen[0] && screen[0] <= 640.0f + near_dist) {
        return 1;
    }
    if (preburst_distance_on_screen(this, screen[0], -near_dist, 640.0f + near_dist)) {
        return 1;
    }
    if (preburst_distance_reaches(this)) {
        Vec view;
        transform_point_by_current_matrix(&this->position.x, &view);
        if (preburst_distance_near(this, &view.x, near_dist)) {
            preburst_distance_differs();
            return 1;
        }
    }
    return 0;
}
