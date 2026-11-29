// sonar-override: psov3 .text:0x800FBEA8 seam
// A number's digits in the small font, right to left from x: the game's lines, its glyphs marked as text for the draws
// (seam/screen.c, preburst_draw_text).
#include "preburst_seam.h"

void draw_number_digits(u32 color, s16 value, u16 digits, f32 x, f32 y, f32 scale) {
    TexturedQuad pos;
    s32 id;
    s32 i;
    set_default_alpha_blend();
    begin_screen_draw(1);
    TWindowSubStatusDisp::render_forward();
    set_draw_texture_and_color(0, color);
    preburst_draw_text(1);
    for (i = 0; i < digits; i++) {
        id = get_small_font_glyph_id((u8)(value % 10) + '0');
        x -= ((u8 (*)(s32))get_small_font_glyph_width)(id);
        pos.x0 = x;
        pos.y0 = y;
        ((void (*)(s32, TexturedQuad *))build_small_font_glyph_quad)(id, &pos);
        draw_textured_quad_at_depth(&pos.x0, scale);
        value /= 10;
    }
    preburst_draw_text(0);
    end_screen_draw();
}
