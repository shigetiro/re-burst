// sonar-override: psov3 .text:0x8029EA4C seam
// The sky's reflection kept below a point's height on the screen: the game's lines, the scissor recorded for the draws
// (seam/screen.c). The point's row is inside the frame where it is set, so its conversions are the console's. Nothing
// retires it: it is the reflection's seam.
#include "preburst_seam.h"

s32 set_reflection_scissor(const Vec *point, s32) {
    Vec v;
    if (scene_sora_reflect_active == 0) {
        return 1;
    }
    restore_render_scissor(1);
    project_world_to_screen(NULL, point, &v.x);
    if (v.y >= 0.0f && v.y <= 480.0f) {
        preburst_draw_scissor(0, (s32)((u32)v.y), 640, (s32)((u32)(480.0f - v.y)));
        return 1;
    }
    return 0;
}
