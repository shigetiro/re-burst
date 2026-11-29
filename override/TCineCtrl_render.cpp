// sonar-override: psov3 .text:0x80077BC0 portability
// The quests' letterbox bars. Their color's bytes are written by name, red first and alpha last, and handed on as the
// word; on the host the word holds the bytes in the other order, so the bars' alpha landed in red and they drew with
// alpha 0. Here the word is built from the same bytes by value, red in its top byte and alpha in its low, the console's
// RGBA word. Everything else is the game's.
void TCineCtrl::render() {
    NJS_POINT2COL poly;
    NJS_COLOR col[4];
    NJS_POINT2 pos[4];
    u32 word;
    if (!(alpha <= 0.0f)) {
        TCameraCtrl::restore_full_screen_view();
        set_color_blending_mode(0, 8);
        set_color_blending_mode(1, 6);
        poly.p = pos;
        poly.col = col;
        poly.tex = NULL;
        poly.num = 4;
        rgba.a = alpha;
        word = ((u32)rgba.r << 24) | ((u32)rgba.g << 16) | ((u32)rgba.b << 8) | rgba.a;
        poly.p[0].x = 0.0f;
        poly.p[0].y = 0.0f;
        poly.col[0].color = word;
        poly.p[1].x = 640.0f;
        poly.p[1].y = 0.0f;
        poly.col[1].color = word;
        poly.p[2].x = 640.0f;
        poly.p[2].y = bar_height;
        poly.col[2].color = word;
        poly.p[3].x = 0.0f;
        poly.p[3].y = bar_height;
        poly.col[3].color = word;
        draw_polygon_2d(&poly, 4, 0x16, -10.0f);
        poly.p[0].x = 0.0f;
        poly.p[0].y = 480.0f - bar_height;
        poly.col[0].color = word;
        poly.p[1].x = 640.0f;
        poly.p[1].y = 480.0f - bar_height;
        poly.col[1].color = word;
        poly.p[2].x = 640.0f;
        poly.p[2].y = 480.0f;
        poly.col[2].color = word;
        poly.p[3].x = 0.0f;
        poly.p[3].y = 480.0f;
        poly.col[3].color = word;
        draw_polygon_2d(&poly, 4, 0x16, -10.0f);
        TCameraCtrl::restore_saved_view();
    }
}

