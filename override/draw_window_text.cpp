// sonar-override: psov3 .text:0x8024FD8C seam
// A window's string in the menu font, its control codes read and its lines wrapped and clipped: the game's lines, its
// glyphs marked as text for the draws (seam/screen.c, preburst_draw_text). An empty string draws nothing.
#include "preburst_seam.h"

s32 draw_window_text(f32 *pos, const char *s, s32 color, s32 mode, f32 width) {
    s32 glyph;
    s32 adv;
    s32 ok;
    f32 x;
    f32 y;
    char ch;
    s32 code;
    s32 col;
    s32 flag;
    TexturedQuad q;
    // The original caller passes the advance in a full word.
    typedef void (*SetGlyphExtent)(s32, TexturedQuad *);
    col = color;
    ok = 1;
    flag = 0;
    if (s == NULL) {
        return 1;
    }
    if (*s == 0) {
        return 1;
    }
    if (current_language == LANGUAGE_JAPANESE) {
        flag = 1;
    }
    x = pos[0];
    y = pos[1];
    s = parse_text_control_codes(s, &flag, &col);
    if (mode == 1) {
        col = color;
    }
    reset_gauge(0);
    preburst_draw_text(1);
    while (*s != 0) {
        s = parse_text_control_codes(s, &flag, &col);
        if (mode == 1) {
            col = color;
        }
        if (*s == 0) {
            continue;
        }
        code = *s++ & 0xFF;
        if (code == '\n') {
            if (mode == 0) {
                if (text_draw_mode != 0) {
                    x += 9.0f;
                    width -= 9.0f;
                } else {
                    x = pos[0];
                    y += 20.0f;
                }
            }
            continue;
        }
        if (flag != 0 && ((code & 0xE0) == 0x80 || (code & 0xE0) == 0xE0)) {
            code = (u16)(code << 8);
            code |= (u8)*s++;
        }
        if (width <= 0.0f) {
            ok = 0;
            continue;
        }
        glyph = ((s32 (*)(s32))map_char_to_font_code)(code);
        adv = ((s32 (*)(s32))get_font_char_advance)(glyph);
        if (x + (f32)(u8)adv > text_draw_right_limit_x) {
            x = pos[0];
            y += 20.0f;
        }
        if ((glyph & 0xFFFF) == 0x20) {
            x += (f32)(s32)(u8)adv;
            width -= (f32)(s32)(u8)adv;
            continue;
        }
        q.x0 = x;
        q.y0 = y;
        reinterpret_cast<SetGlyphExtent>(set_glyph_quad_extents)(adv, &q);
        if ((f32)(u8)adv > width) {
            ok = 0;
            q.x1 = q.x0 + width;
        }
        if (text_clip_enabled_flag == 0 || text_draw_clip_context->is_point_in_bounds(&q) != 0) {
            ((void (*)(s32, TexturedQuad *, s32))bind_menu_font_glyph)(glyph, &q, col);
            reinterpret_cast<SetGlyphExtent>(set_glyph_quad_extents)(adv, &q);
            if ((f32)(u8)adv > width) {
                q.x1 = q.x0 + width;
            }
            if (text_clip_enabled_flag != 0) {
                text_draw_clip_context->clip_textured_quad(&q);
            }
            text_draw_clip_context->transform_quad(&q);
            draw_textured_quad_at_depth(&q.x0, text_draw_depth);
        }
        x += (f32)(u8)adv;
        width -= (f32)(u8)adv;
    }
    preburst_draw_text(0);
    end_render_forward();
    return ok;
}
