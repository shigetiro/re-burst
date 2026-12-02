// sonar-override: psov3 .text:0x803D8D1C seam
// The game's projection of a point of the scene to the frame, through the current matrix or mtx, GX's projection and
// its viewport (GXProject), handed to the screen's seam as well, with whether the point lies before the eye
// (seam/screen.c, preburst_draw_scene_point): what the object projecting it in its render draws after it of the game's
// 2D, as a speech balloon at its speaker's head, an item's name or a damage number, is the game's UI at that point of
// the scene, which keeps to the point on any display and at any UI scale. The seam keeps no point outside a render, as
// the game's updates' tests of what is in view. Everything else is the game's. Nothing in the decompilation retires it:
// the point is the port's, which the console has no use for.
#include "preburst_seam.h"

void project_world_to_screen(u8 *mtx, const Vec *pos, f32 *out) {
    f32 proj[7];
    f32 vp[6];
    f32 sz;
    f32 sy;
    f32 sx;
    MtxP m;
    GXGetProjectionv(proj);
    GXGetViewportv(vp);
    if (mtx == 0) {
        m = *current_matrix;
    } else {
        m = (MtxP)mtx;
    }
    GXProject(pos->x, pos->y, pos->z, m, proj, vp, &sx, &sy, &sz);
    out[0] = sx;
    out[1] = sy;
    // Before the eye: an orthographic projection's every point (proj[0] is GX_ORTHOGRAPHIC's 1), a perspective one's
    // with the eye's z below 0, as the camera looks down -z.
    const f32 eye_z = m[2][0] * pos->x + m[2][1] * pos->y + m[2][2] * pos->z + m[2][3];
    preburst_draw_scene_point(out, proj[0] != 0.0f || eye_z < 0.0f);
}
