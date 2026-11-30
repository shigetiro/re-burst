// sonar-override: psov3 .text:0x8024FD8C seam
// A window's string in the menu font, its control codes read and its lines wrapped and clipped: the game's lines, its
// glyphs marked as text for the draws (seam/screen.c, preburst_draw_text). An empty string draws nothing.
//
// The font's functions are called by their own types. The original (WindowTextDraw.cpp) calls each through a cast of
// its name to a function of words: on the console a u8 or u16 result fills the register and a narrow parameter is
// read from a whole word that the caller made. On the host a narrow result fills its low bits only and the rest is
// what the call before left, and a callee may read a narrow parameter's whole word: Clang's get_font_char_advance
// returns a two-byte glyph's 18 in one byte over the glyph's code, and its set_glyph_quad_extents made the float from
// the word, so that build's quad of such a glyph ran to the clip's edge. pso-decomp calling them by their own types
// in draw_window_text lets this file follow the original again line for line.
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
        glyph = map_char_to_font_code((u16)code);
        adv = get_font_char_advance((u16)glyph);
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
        set_glyph_quad_extents((u8)adv, &q);
        if ((f32)(u8)adv > width) {
            ok = 0;
            q.x1 = q.x0 + width;
        }
        if (text_clip_enabled_flag == 0 || text_draw_clip_context->is_point_in_bounds(&q)) {
            bind_menu_font_glyph((u16)glyph, &q, col);
            set_glyph_quad_extents((u8)adv, &q);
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
