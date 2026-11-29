// sonar-override: psov3 .text:0x801FA880 portability
// The radar's and the Area Map's dark backing. The game puts its alpha in the word's fourth byte, the console's low
// byte; on the host that byte is the top one, red, so the backing drew with alpha 0 and was not seen. Here the alpha is
// put in the low byte by value, the word the console made. Everything else is the game's.
void TRaderMapCore::draw_backdrop(TRaderMapCore *unused, s32 mode) {
    NJS_POINT2 pos[4];
    NJS_POINT2COL desc;
    NJS_COLOR colors[4];
    u32 color;
    NJS_POINT2 *origin;
    NJS_POINT2 *size;
    desc.p = pos;
    desc.col = colors;
    desc.tex = NULL;
    desc.num = 4;
    color = (u8)radar_backdrop_alpha[mode];
    origin = &radar_backdrop_origin[mode];
    size = &radar_backdrop_size[mode];
    pos[0].x = origin->x;
    pos[0].y = origin->y;
    pos[1].x = origin->x + size->x;
    pos[1].y = origin->y;
    pos[2].x = origin->x + size->x;
    pos[2].y = origin->y + size->y;
    pos[3].x = origin->x;
    pos[3].y = origin->y + size->y;
    colors[0].color = color;
    colors[1].color = color;
    colors[2].color = color;
    colors[3].color = color;
    set_default_alpha_blend();
    begin_effect_render();
    draw_polygon_2d(&desc, 4, 0x16, -10.0f);
    end_effect_render();
}
