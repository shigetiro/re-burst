// sonar-override: psov3 .text:0x803D8D1C seam
// The game's projection of a point of the scene to the frame, through the current matrix or mtx, by the projection
// and viewport the draws hold, as GXProject places it (seam/screen.c, preburst_draw_project), handed to the screen's
// seam as well, with whether the point lies before the eye (preburst_draw_scene_point): what the object projecting it
// in its render draws after it of the game's 2D, as a speech balloon at its speaker's head, an item's name or a damage
// number, is the game's UI at that point of the scene, which keeps to the point on any display and at any UI scale.
// The seam keeps no point outside a render, as the game's updates' tests of what is in view. Nothing in the
// decompilation retires it: the view is the draws' seam, and the point is the port's, which the console has no use for.
#include "preburst_seam.h"

void project_world_to_screen(u8 *mtx, const Vec *pos, f32 *out) {
    MtxP m;
    if (mtx == 0) {
        m = *current_matrix;
    } else {
        m = (MtxP)mtx;
    }
    const f32 point[3] = {pos->x, pos->y, pos->z};
    const int32_t in_front = preburst_draw_project(m, point, out);
    preburst_draw_scene_point(out, in_front);
}
