// sonar-override: psov3 .text:0x8024CE68 change
// Replaces the two hardcoded untextured teal border lines (0x00EDFF draw_color_lines calls in
// TWindowCtrlMain.cpp:670-684) with thin quads sampling the top-left and bottom-right edge texels of the bottom-left
// rounded corner tile in hud_texlist[11] (team-osp/re-burst#11). Default visuals stay identical, while a UI texture
// mod that edits or hides the corner line in hud_texlist[11] now automatically hides or recolors lines 1 and 2 as well.
#include "preburst_seam.h"

void draw_menu_backdrop_gradients(s32 viewport_index) {
    NJS_POINT2 verts[4];
    TexturedQuad q;
    NJS_POINT2COL poly;
    NJS_COLOR colors[4];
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
    // Line 3: bottom-left rounded corner tile (16x16 at texels 1..17, 239..255).
    q.x0 = s->left;
    q.y0 = s->bottom - 16.0f;
    q.x1 = 16.0f + s->left;
    q.y1 = s->bottom;
    q.u0 = 0.00390625f;
    q.v0 = 0.93359375f;
    q.u1 = 0.06640625f;
    q.v1 = 0.99609375f;
    draw_textured_quad_at_depth(&q.x0, 0.1f);

    // Line 1 (vertical left border): sample the top-left edge texel of the corner tile.
    q.x0 = s->left - 0.5f;
    q.y0 = s->top;
    q.x1 = s->left + 0.5f;
    q.y1 = s->bottom - 16.0f;
    q.u0 = 0.005859375f;
    q.v0 = 0.935546875f;
    q.u1 = 0.005859375f;
    q.v1 = 0.935546875f;
    draw_textured_quad_at_depth(&q.x0, 0.1f);

    // Line 2 (horizontal bottom border): sample the bottom-right edge texel of the corner tile.
    q.x0 = 16.0f + s->left;
    q.y0 = s->bottom - 0.5f;
    q.x1 = s->right;
    q.y1 = s->bottom + 0.5f;
    q.u0 = 0.064453125f;
    q.v0 = 0.994140625f;
    q.u1 = 0.064453125f;
    q.v1 = 0.994140625f;
    draw_textured_quad_at_depth(&q.x0, 0.1f);
    end_screen_draw();
}
