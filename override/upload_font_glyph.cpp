// sonar-override: psov3 .text:0x80145190 seam
// A glyph written into the menu font's page: the game's lines, and the textures made from the page made again when
// next drawn (seam/texture.c), where the game stores the page from its cache.
#include "preburst_seam.h"

void upload_font_glyph(u16 c, MenuGlyphEntry *g) {
    u8 *tex;
    u32 i;
    u32 j;
    u8 *src;
    u8 x;
    u8 y;
    g->code = c;
    if (c >= 0xE000) {
        c -= 0xDF20;
    }
    g->width = get_font_char_advance(c);
    tex = (u8 *)menu_font_glyph_pixel_buffers[g->page];
    y = g->y;
    x = g->x;
    src = menu_font_glyph_data + (u16)(c - 0x20) * 0x5A;
    for (j = 0; j < 0x12; j++) {
        for (i = 0; i < 5; i++) {
            u8 b = *src;
            u8 *dst = tex + calc_ci4_tile_offset((u32)(x + i * 4), (u32)(y + j));
            pack_ci4_texels(dst, b);
            src++;
        }
    }
    preburst_draw_texels_changed(tex, 0x8000);
    DCStoreRange(tex, 0x8000);
    menu_font_upload_flags |= 1;
}
