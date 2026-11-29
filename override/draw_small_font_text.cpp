// sonar-override: psov3 .text:0x800FBFD8 seam
// A string in the small font, its glyphs from the atlas it shares with the HUD's art: the game's lines, its glyphs
// marked as text for the draws (seam/screen.c, preburst_draw_text).
#include "preburst_seam.h"

void draw_small_font_text(u32 color, const char *s, f32 x, f32 y, f32 scale) {
    TexturedQuad pos;
    s32 id;
    set_default_alpha_blend();
    begin_screen_draw(1);
    TWindowSubStatusDisp::render_forward();
    set_draw_texture_and_color(0, color);
    preburst_draw_text(1);
    while (*s != 0) {
        u8 c = *s++;
        pos.x0 = x;
        pos.y0 = y;
        id = get_small_font_glyph_id(c);
        ((void (*)(s32, TexturedQuad *))build_small_font_glyph_quad)(id, &pos);
        draw_textured_quad_at_depth(&pos.x0, scale);
        x += ((u8 (*)(s32))get_small_font_glyph_width)(id);
    }
    preburst_draw_text(0);
    end_screen_draw();
}
