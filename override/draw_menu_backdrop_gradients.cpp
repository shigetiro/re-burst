// sonar-override: psov3 .text:0x8024CE68 seam
// The in-game pause/start menu backdrop and viewport border lines (team-osp/re-burst#11): identical to
// TWindowCtrlMain.cpp, except the two hardcoded untextured teal border lines (0x00EDFF) and the matching bottom-left
// rounded corner quad are gated on port.ingame_menu_lines (seam/menu_lines.cpp).
#include "preburst_seam.h"

void draw_menu_backdrop_gradients(s32 viewport_index) {
    NJS_POINT2 verts[4];
    TexturedQuad q;
    NJS_POINT2COL poly;
    NJS_COLOR colors[4];
    NJS_POINT2COL line;
    NJS_POINT2 lverts[2];
    NJS_COLOR lcolors[2];
    WindowControlState *s;
    f32 alpha;
    s32 a;
    f32 y;

    s = get_window_control_state(viewport_index);
    alpha = s->backdrop_alpha;
    if (alpha <= 0.0f) {
        return;
    }
    poly.p = verts;
    poly.col = colors;
    poly.tex = NULL;
    poly.num = 4;
    colors[0].color = 0xFF000000;
    colors[1].color = 0xFF000000;
    colors[2].color = 0xFF000000;
    colors[3].color = 0xFF000000;
    verts[0].x = 0.0f;
    verts[0].y = 0.0f;
    verts[1].x = 0.5f * s->left;
    verts[1].y = 0.0f;
    verts[2].x = 0.5f * s->left;
    verts[2].y = 480.0f;
    verts[3].x = 0.0f;
    verts[3].y = 480.0f;
    draw_strip_swap_color(&poly, 4, 0x16, -10.0f);

    verts[0].x = 0.5f * s->left;
    verts[0].y = __fnmsubs(0.5f, 480.0f - s->bottom, 480.0f);
    verts[1].x = 640.0f;
    verts[1].y = __fnmsubs(0.5f, 480.0f - s->bottom, 480.0f);
    verts[2].x = 640.0f;
    verts[2].y = 480.0f;
    verts[3].x = 0.5f * s->left;
    verts[3].y = 480.0f;
    draw_strip_swap_color(&poly, 4, 0x16, -10.0f);

    colors[2].color = 0;
    colors[3].color = 0;
    verts[0].x = 0.5f * s->left;
    verts[0].y = 0.0f;
    verts[1].x = 0.5f * s->left;
    verts[1].y = __fnmsubs(0.5f, 480.0f - s->bottom, 480.0f);
    verts[2].x = s->left;
    verts[2].y = __fnmsubs(0.5f, 480.0f - s->bottom, 480.0f);
    verts[3].x = s->left;
    verts[3].y = 0.0f;
    draw_strip_swap_color(&poly, 4, 0x16, -10.0f);

    verts[0].x = 0.5f * s->left;
    verts[0].y = __fnmsubs(0.5f, 480.0f - s->bottom, 480.0f);
    verts[1].x = 640.0f;
    verts[1].y = __fnmsubs(0.5f, 480.0f - s->bottom, 480.0f);
    verts[2].x = 640.0f;
    verts[2].y = s->bottom;
    verts[3].x = 0.5f * s->left;
    verts[3].y = s->bottom;
    draw_strip_swap_color(&poly, 4, 0x16, -10.0f);

    begin_screen_draw(1);
    set_texture_list(hud_texlist);
    a = (s32)(255.0f * alpha) << 24;
    set_draw_texture_and_color(11, a | 0xFFFFFF);

    for (y = s->bottom; y > 0.0f; y -= 16.0f) {
        q.x0 = 0.0f;
        q.y0 = y - 16.0f;
        q.x1 = s->left;
        q.y1 = y;
        q.u0 = 0.07421875f;
        q.v0 = 0.93359375f;
        q.u1 = 0.13671875f;
        q.v1 = 0.99609375f;
        draw_textured_quad_at_depth(&q.x0, 0.1f);
    }
    for (y = s->bottom; y < 480.0f; y += 16.0f) {
        q.x0 = 0.0f;
        q.y0 = y;
        q.x1 = 640.0f;
        q.y1 = 16.0f + y;
        q.u0 = 0.07421875f;
        q.v0 = 0.93359375f;
        q.u1 = 0.13671875f;
        q.v1 = 0.99609375f;
        draw_textured_quad_at_depth(&q.x0, 0.1f);
    }
    const int32_t show_lines = preburst_ingame_menu_lines();
    if (show_lines) {
        q.x0 = s->left;
        q.y0 = s->bottom - 16.0f;
        q.x1 = 16.0f + s->left;
        q.y1 = s->bottom;
        q.u0 = 0.00390625f;
        q.v0 = 0.93359375f;
        q.u1 = 0.06640625f;
        q.v1 = 0.99609375f;
        draw_textured_quad_at_depth(&q.x0, 0.1f);
    } else {
        // Keep the 16x16 concave rounded corner using the scanline tile so no teal border line is drawn.
        static const f32 corner_arc_width[16] = {
            0.008f, 0.070f, 0.197f, 0.388f, 0.646f, 0.975f, 1.380f, 1.867f,
            2.445f, 3.126f, 3.927f, 4.876f, 6.013f, 7.412f, 9.236f, 12.031f,
        };
        for (s32 i = 0; i < 16; i++) {
            const f32 dx = corner_arc_width[i];
            q.x0 = s->left;
            q.y0 = s->bottom - 16.0f + (f32)i;
            q.x1 = s->left + dx;
            q.y1 = q.y0 + 1.0f;
            q.u0 = 0.07421875f;
            q.u1 = 0.07421875f + (dx / 16.0f) * 0.0625f;
            q.v0 = 0.93359375f + ((f32)i / 16.0f) * 0.0625f;
            q.v1 = 0.93359375f + ((f32)(i + 1) / 16.0f) * 0.0625f;
            draw_textured_quad_at_depth(&q.x0, 0.1f);
        }
    }
    end_screen_draw();

    if (!show_lines) {
        return;
    }

    line.p = lverts;
    line.col = lcolors;
    line.tex = NULL;
    line.num = 2;
    lcolors[1].color = lcolors[0].color = a | 0xEDFF;
    lverts[0].x = s->left;
    lverts[0].y = s->top;
    lverts[1].x = s->left;
    lverts[1].y = s->bottom - 16.0f;
    draw_color_lines(&line, 2, 4, -10.0f);
    lverts[0].x = 16.0f + s->left;
    lverts[0].y = s->bottom;
    lverts[1].x = s->right;
    lverts[1].y = s->bottom;
    draw_color_lines(&line, 2, 4, -10.0f);
}
