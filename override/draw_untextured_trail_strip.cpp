// sonar-override: psov3 .text:0x803DF5E4 seam
// A trail in the camera's space, untextured, in the state its caller's setup_world_color_draw set: the game's lines,
// its vertices drawn as one frame mesh on the strips' seam (seam/strip.cpp), each color word turned from ARGB to RGBA
// as the console turns it. The console draws it under the scene's fog (apply_scene_fog's GXSetFog,
// src/pso/render/SceneFog.cpp:60); here it is drawn without fog until step 17f's lighting seam gives it. Nothing
// retires it: it is the draws' seam.
#include "preburst_seam.h"

void draw_untextured_trail_strip(TrailStripVertex *vertices, int count) {
    s32 n;
    TrailStripVertex *v;
    u32 c;
    preburst_screen_vertex *out;
    v = vertices;
    n = (s32)count;
    out = preburst_strip_begin(PREBURST_STRIP_TRAIL, __builtin_return_address(0), vertices, GX_TRIANGLESTRIP,
                               n > 0 ? (u32)n : 0, 0);
    for (; out != NULL && n != 0; n--) {
        c = v->color;
        preburst_screen_put(out, v->x, v->y, v->z, ((c & 0xFFFFFF) << 8) | ((c & 0xFF000000) >> 24), 0.0f, 0.0f);
        out++;
        v++;
    }
    preburst_strip_end();
}
