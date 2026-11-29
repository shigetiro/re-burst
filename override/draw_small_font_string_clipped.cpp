// sonar-override: psov3 .text:0x8024FBB0 seam
// A string in the small font, clipped to a width and the window's clip: the game's lines, its glyphs marked as text
// for the draws (seam/screen.c, preburst_draw_text). An empty string draws nothing.
#include "preburst_seam.h"

s32 draw_small_font_string_clipped(f32 *pos, const char *s, u32 color, f32 width) {
    s32 ok;
    f32 x;
    f32 y;
    s32 glyph;
    u8 adv;
    s32 c;
    TexturedQuad q;
    ok = 1;
    if (s == NULL) {
        return 1;
    }
    if (*s == 0) {
        return 1;
    }
    x = pos[0];
    y = pos[1];
    begin_screen_draw(1);
    TWindowSubStatusDisp::render_forward();
    set_draw_texture_and_color(0, color);
    preburst_draw_text(1);
    while (*s != 0) {
        c = (u8)*s++;
        if (c == 0x20) {
            x += 5.0f;
            width -= 5.0f;
        } else if (width <= 0.0f) {
            ok = 0;
        } else {
            glyph = get_small_font_glyph_id(c);
            adv = get_small_font_glyph_width(glyph);
            q.x0 = x;
            q.y0 = y;
            if (text_draw_mode != 0) {
                calc_plain_glyph_quad(glyph, &q);
            } else {
                build_small_font_glyph_quad(glyph, &q);
            }
            if ((f32)adv > width) {
                ok = 0;
                q.x1 = q.x0 + width;
            }
            x += (f32)adv;
            width -= (f32)adv;
            if (text_clip_enabled_flag == 0 || text_draw_clip_context->clip_textured_quad(&q) != 0) {
                text_draw_clip_context->transform_quad(&q);
                draw_textured_quad_at_depth(&q.x0, text_draw_depth);
            }
        }
    }
    preburst_draw_text(0);
    end_screen_draw();
    return ok;
}
