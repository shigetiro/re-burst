// sonar-override: psov3 .text:0x801E341C seam
// A list of lines in the camera's space, or a strip of them with flags & 0x10: the game's lines, its vertices drawn as
// one frame mesh on the strips' seam (seam/strip.cpp), each color word turned from ARGB to RGBA as the console turns
// it, and the width GXSetLineWidth would set, current_line_width in sixths of a pixel, handed to the seam, which draws
// each line as a quad that wide. The console draws them under the scene's fog (apply_scene_fog's GXSetFog,
// src/pso/render/SceneFog.cpp:60); here they are drawn without fog until step 17f's lighting seam gives it. Nothing
// retires it: it is the draws' seam.
#include "preburst_seam.h"

void draw_line_list(NJS_POINT3COL *l, s32 count, u32 flags) {
    Vec *p;
    u32 *c;
    preburst_screen_vertex *out;
    load_camera_view_matrix();
    if (flags & 4) {
        setup_blended_color_draw();
    } else {
        setup_opaque_color_draw();
    }
    out = preburst_strip_begin(PREBURST_STRIP_LINE, __builtin_return_address(0), l->p,
                               (flags & 0x10) ? GX_LINESTRIP : GX_LINES, count > 0 ? (u32)count * 2 : 0,
                               (u8)current_line_width);
    p = l->p;
    c = l->col;
    while (out != NULL && count > 0) {
        preburst_screen_put(out, p->x, p->y, p->z, (*c << 8) | (*c >> 24), 0.0f, 0.0f);
        out++;
        c++;
        p++;
        preburst_screen_put(out, p->x, p->y, p->z, (*c << 8) | (*c >> 24), 0.0f, 0.0f);
        out++;
        if (!(flags & 0x10)) {
            p++;
            c++;
        }
        count--;
    }
    preburst_strip_end();
    draw_2d_stub();
    reset_line_width();
}
