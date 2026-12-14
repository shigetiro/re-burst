// sonar-override: psov3 .text:0x80084EBC portability
// The light trails: gun shots, attack swings, weapons that trail a light and camera lamps. Each corner's color is a
// StarLightColor whose bytes the game writes by name, alpha first, and hands on as the word; on the host the word
// holds the bytes in the other order, so red and green swapped and alpha came from blue, and a trail with no blue was
// not seen. Here each word is built from the same bytes by value, alpha in its top byte, the console's ARGB word.
// Everything else is the game's.
void TEffStarLight2D::draw_segment(NJS_POINT2 *a, NJS_POINT2 *b, NJS_POINT2 *c, NJS_POINT2 *d, s32 index) {
    NJS_POINT2 vertices[4];
    NJS_POINT2COL polygon;
    NJS_COLOR colors[4];
    StarLightColor start_color;
    StarLightColor end_color;
    u8 alpha = parameters.color.channels.a;
    f32 step = parameters.alpha_step;
    f32 start_alpha = __fmadds((f32)index, step, (f32)alpha);
    f32 end_alpha = __fmadds(index + 1, step, (f32)alpha);
    f32 clamped_start = start_alpha < 0.0f ? 0.0f : start_alpha < 255.0f ? start_alpha : 255.0f;
    f32 clamped_end = end_alpha < 0.0f ? 0.0f : end_alpha < 255.0f ? end_alpha : 255.0f;
    if (parameters.blend_mode == 0) {
        set_additive_blend();
    }
    u8 r = parameters.color.channels.r;
    u8 g = parameters.color.channels.g;
    u8 b_color = parameters.color.channels.b;
    start_color.channels.a = clamped_start;
    polygon.p = vertices;
    polygon.col = colors;
    polygon.tex = 0;
    polygon.num = 4;
    end_color.channels.a = clamped_end;
    polygon.p[0].x = a->x;
    polygon.p[0].y = a->y;
    start_color.channels.r = r;
    start_color.channels.g = g;
    start_color.channels.b = b_color;
    polygon.col[0].color = ((u32)start_color.channels.a << 24) | ((u32)start_color.channels.r << 16) |
                           ((u32)start_color.channels.g << 8) | start_color.channels.b;
    polygon.p[1].x = b->x;
    polygon.p[1].y = b->y;
    polygon.col[1].color = ((u32)start_color.channels.a << 24) | ((u32)start_color.channels.r << 16) |
                           ((u32)start_color.channels.g << 8) | start_color.channels.b;
    end_color.channels.r = r;
    end_color.channels.g = g;
    end_color.channels.b = b_color;
    polygon.p[2].x = c->x;
    polygon.p[2].y = c->y;
    polygon.col[2].color = ((u32)end_color.channels.a << 24) | ((u32)end_color.channels.r << 16) |
                           ((u32)end_color.channels.g << 8) | end_color.channels.b;
    polygon.p[3].x = d->x;
    polygon.p[3].y = d->y;
    polygon.col[3].color = ((u32)end_color.channels.a << 24) | ((u32)end_color.channels.r << 16) |
                           ((u32)end_color.channels.g << 8) | end_color.channels.b;
    draw_strip_swap_color(&polygon, 4, 7, -15.0f);
}
