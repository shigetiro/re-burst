// sonar-override: psov3 .text:0x8014556C seam
// A string in the menu font, its control codes read: the game's lines, its glyphs marked as text for the draws
// (seam/screen.c, preburst_draw_text). An empty string draws nothing.
#include "preburst_seam.h"

void draw_menu_font_string(const char *s, s32 color, u32 flags, f32 x, f32 y, f32 scale) {
    s32 mb = 0;
    TexturedQuad quad;
    s32 c;
    unsigned char hi;
    u8 lo;
    int code;
    u8 w;
    if (*s == 0) {
        return;
    }
    if (current_language == LANGUAGE_JAPANESE) {
        mb = 1;
    }
    quad.x0 = x;
    quad.y0 = y;
    set_default_alpha_blend();
    reset_gauge(0);
    preburst_draw_text(1);
    flags &= 1;
    while (*s != 0) {
        s = parse_text_control_codes(s, &mb, 0);
        c = *(u8 *)s;
        if ((s8)c == 0) {
            continue;
        }
        hi = c;
        s++;
        if (c == 10) {
            if (flags != 0) {
                quad.x0 += 9.0f;
            } else {
                quad.x0 = x;
                quad.y0 += 20.0f;
            }
        } else if (c == 0x20) {
            quad.x0 += 9.0f;
        } else {
            if (mb != 0 && ((c & 0xE0) == 0x80 || (c & 0xE0) == 0xE0)) {
                lo = *(u8 *)s;
                s++;
            } else {
                lo = hi;
                hi = 0;
            }
            code = (hi << 8) & 0xFF00;
            code = code | lo;
            w = bind_menu_font_glyph(((u16 (*)(u32))map_char_to_font_code)(code), &quad, color);
            set_glyph_quad_extents(w, &quad);
            draw_textured_quad_at_depth(&quad.x0, scale);
            quad.x0 += (f32)w;
        }
    }
    preburst_draw_text(0);
    end_render_forward();
}
