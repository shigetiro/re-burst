// sonar-override: psov3 .text:0x801E3784 seam
// A fan in the camera's space, textured with the context's texture when flags & 8: the game's lines, its vertices
// drawn as one frame mesh on the strips' seam (seam/strip.cpp), each color word as the game wrote it. The console draws
// it under the scene's fog (apply_scene_fog's GXSetFog, src/pso/render/SceneFog.cpp:60); here it is drawn without fog
// until step 17f's lighting seam gives it. Nothing retires it: it is the draws' seam.
#include "preburst_seam.h"

void draw_tri_fan_3d(NJS_POINT3COL *fan, s32 count, u32 flags) {
    Vec *p;
    NJS_TEX *uv;
    u32 *c;
    s32 i;
    preburst_screen_vertex *out;
    load_camera_view_matrix();
    if (flags & 8) {
        if (flags & 4) {
            setup_blended_textured_draw();
        } else {
            setup_opaque_textured_draw();
        }
        load_context_texture_obj();
    } else if (flags & 4) {
        setup_blended_color_draw();
    } else {
        setup_opaque_color_draw();
    }
    out = preburst_strip_begin(PREBURST_STRIP_FAN, __builtin_return_address(0), fan->p, GX_TRIANGLEFAN,
                               count > 0 ? (u32)count : 0, 0);
    c = fan->col;
    p = fan->p;
    uv = fan->tex;
    for (i = 0; out != NULL && i < count; i++) {
        preburst_screen_put(out, p->x, p->y, p->z, *c, 0.0f, 0.0f);
        if (flags & 8) {
            out->uv[0] = uv->u / 255.0f;
            out->uv[1] = uv->v / 255.0f;
            uv++;
        }
        out++;
        p++;
        c++;
    }
    preburst_strip_end();
    draw_2d_stub();
    end_primitive_draw();
}
