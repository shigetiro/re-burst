// sonar-override: psov3 .text:0x801E35C4 seam
// A 2D polygon, filled as a fan or outlined: the game's lines, its vertices drawn on the screen's seam (seam/screen.c).
// The console reads each point's color word, and for a textured fan its texture coordinate from the same word, its
// high half then its low half; the seam reads them by value, as the game wrote the word.
#include "preburst_seam.h"

void draw_polygon_2d(NJS_POINT2COL *poly, s32 count, u32 flags, f32 depth) {
    ColorLineList tmp;
    ColorLineVertex v[2];
    u32 c[2];
    u32 tex;
    NJS_POINT2 *pts;
    s32 i;
    NJS_COLOR *cols;
    preburst_screen_vertex *out;
    if (!(flags & 2)) {
        tmp.verts = v;
        tmp.colors = c;
        tmp.tex = poly->tex;
        tmp.count = 2;
        draw_color_lines(reinterpret_cast<ColorLineList *>(poly), count, flags | 0x10, depth);
        copy_vec2((&v[0]), &poly->p[0]);
        copy_vec2((&v[1]), &poly->p[poly->num - 1]);
        copy_u32(&c[0], &poly->col[0].color);
        copy_u32(&c[1], &poly->col[poly->num - 1].color);
        draw_color_lines(&tmp, 2, flags, depth);
        return;
    }
    load_screen_space_matrix();
    tex = flags & 8;
    if (tex) {
        if (flags & 4) {
            setup_blended_textured_draw();
        } else {
            setup_opaque_textured_draw();
        }
    } else if (flags & 4) {
        setup_blended_color_draw();
    } else {
        setup_opaque_color_draw();
    }
    out = preburst_screen_begin(GX_TRIANGLEFAN, count);
    pts = poly->p;
    cols = poly->col;
    for (i = 0; out != NULL && i < count; pts++, cols++, out++, i++) {
        preburst_screen_put(out, pts->x * depth, pts->y * depth, depth, cols->color, 0.0f, 0.0f);
        if (tex) {
            out->uv[0] = (f32)(s16)(cols->color >> 16) / 255.0f;
            out->uv[1] = (f32)(s16)cols->color / 255.0f;
        }
    }
    preburst_screen_end();
    draw_2d_stub();
}
