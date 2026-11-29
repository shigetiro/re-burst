// sonar-override: psov3 .text:0x803205C4 portability
// Olga Flow's after-image trail. Each corner's color is its point's RGBA word with the alpha, the console's low byte,
// scaled by the trail's age through the word's fourth byte; on the host that byte is the top one, red, so the trail
// stayed opaque and its red faded. Here the alpha is read and written in the word's low byte by value. Everything else
// is the game's.
void TBoss6Zanzo::draw_trail() {
    Boss6TrailFrame *frame;
    Boss6TrailFrame *end;
    Boss6TrailFrame *prev;
    f32 step;
    f32 alpha;
    f32 prev_alpha;
    f32 next_alpha;
    s32 drawn;
    s32 i;
    u32 colors[4];
    NJS_POINT3COL quad;
    Vec positions[4];

    step = 1.0f / frame_count;
    alpha = 1.0f;
    frame = frames;
    end = frame + frame_count;
    drawn = 0;
    for (; frame < end; frame++) {
        if (frame == frames || frame->active == 0 || prev->active == 0) {
            drawn = 0;
        } else {
            if (!drawn) {
                prev_alpha = 0.0f;
            }
            next_alpha = alpha;
            if (frame == end - 1 || frame[1].active == 0) {
                next_alpha = 0.0f;
            }
            quad.col = colors;
            quad.tex = NULL;
            quad.num = 4;
            quad.p = positions;
            // Each packed RGBA color retains RGB while its alpha fades.
            for (i = 0; i < point_count - 1; i++) {
                {
                    Boss6TrailPoint *p = &prev->points[i];
                    colors[0] = (p->color & ~0xFFu) | (u8)(prev_alpha * (u8)p->color);
                    VecCopy(&positions[0], &p->position);
                }
                {
                    Boss6TrailPoint *p = prev->points + i + 1;
                    colors[1] = (p->color & ~0xFFu) | (u8)(prev_alpha * (u8)p->color);
                    VecCopy(&positions[1], &p->position);
                }
                {
                    Boss6TrailPoint *p = frame->points + i + 1;
                    colors[2] = (p->color & ~0xFFu) | (u8)(next_alpha * (u8)p->color);
                    VecCopy(&positions[2], &p->position);
                }
                {
                    Boss6TrailPoint *p = &frame->points[i];
                    colors[3] = (p->color & ~0xFFu) | (u8)(next_alpha * (u8)p->color);
                    VecCopy(&positions[3], &p->position);
                }
                draw_tri_fan_3d(&quad, 4, 7);
            }
            drawn = 1;
        }
        prev_alpha = alpha;
        prev = frame;
        alpha -= step;
    }
}
