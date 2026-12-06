// sonar-override: psov3 .text:0x801582C4 enhancement
// The game's near-depth cull on map objects and doors (TObjMapObject::render, TODoor*): hides an object whose center
// lies closer than -radius along view z. Under extended draw distance, widescreen, or shadow/light reach, ask the draw
// distance seam before hiding it so doors and nearby map objects do not pop out when close to the camera.
// With the settings at their defaults the seam answers 0 and every line is the game's. Nothing in the decompilation
// retires it: the hook is the port's enhancement.
#include "preburst_seam.h"

s32 TObjMapObject::is_in_view_depth(f32 min_radius) {
    Vec view;
    if (bodies != NULL) {
        f32 radius = get_collision_body_radius(0);
        if (radius < min_radius) {
            radius = min_radius;
        }
        matrix_mult_vec(NULL, &position, &view);
        if (view.z > -radius) {
            if (!preburst_distance_near(this, &view.x, radius)) {
                return 0;
            }
            preburst_distance_differs();
        }
    }
    return 1;
}
