// sonar-override: psov3 .text:0x800F7E28 portability
// The floors' fade, its word built from its bytes by value, red in its top byte and alpha in its low, the word the
// console's bytes made, where the host's make another (TScreenFadeController.h's union): on the host the fade's alpha
// landed in red and its red in alpha, so a fade to black drew nothing. Everything else is the game's.
void TScreenFadeController::render() {
    NJS_POINT2COL q;
    NJS_COLOR col[4];
    NJS_POINT2 pos[4];
    u32 word;

    TCameraCtrl::restore_full_screen_view();
    set_color_blending_mode(0, 8);
    set_color_blending_mode(1, 6);
    q.p = pos;
    q.col = col;
    q.tex = NULL;
    q.num = 4;
    color[3] = (s32)alpha;
    word = ((u32)color[0] << 24) | ((u32)color[1] << 16) | ((u32)color[2] << 8) | color[3];
    q.p[0].x = (0.0f);
    q.p[0].y = (0.0f);
    q.col[0].color = word;
    q.p[1].x = (6.4e+02f);
    q.p[1].y = (0.0f);
    q.col[1].color = word;
    q.p[2].x = (6.4e+02f);
    q.p[2].y = (4.8e+02f);
    q.col[2].color = word;
    q.p[3].x = (0.0f);
    q.p[3].y = (4.8e+02f);
    q.col[3].color = word;
    if ((0.0f) != (f32)color[3]) {
        draw_polygon_2d(&q, 4, 0x16, (-1e+01f));
    }
    TCameraCtrl::restore_saved_view();
}
