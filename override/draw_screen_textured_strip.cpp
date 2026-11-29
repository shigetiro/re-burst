// sonar-override: psov3 .text:0x803E2810 seam
// A strip of the screen's textured vertices: the game's lines, its vertices drawn on the screen's seam
// (seam/screen.c).
#include "preburst_seam.h"

void draw_screen_textured_strip(ScreenTexturedVertex *vertices, s32 count, s32 blended) {
    f32 inv_w;
    u32 color;
    preburst_screen_vertex *v;
    load_screen_space_matrix();
    if (blended != 0) {
        setup_blended_textured_draw();
    } else {
        setup_opaque_textured_draw();
    }
    load_context_texture_obj();
    v = preburst_screen_begin(GX_TRIANGLESTRIP, count);
    for (; v != NULL && count > 0; count--, v++) {
        inv_w = -1.0f / vertices->w;
        color = vertices->color;
        preburst_screen_put(v, vertices->x * inv_w, vertices->y * inv_w, inv_w,
                            ((color & 0xFFFFFF) << 8) | ((color & 0xFF000000) >> 24), vertices->s, vertices->t);
        vertices++;
    }
    preburst_screen_end();
    end_primitive_draw();
}
