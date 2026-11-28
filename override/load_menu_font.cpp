// sonar-override: psov3 .text:0x80145804 portability
// The palette's four colors stored in the console's byte order, as GX reads a palette (init_and_load_tlut's seam takes
// TMEM's order), where the game's stores of each as a value leave the host's. Everything else is the game's.
#include <sonar/endian.h>

void load_menu_font(void) {
    u32 m;
    u32 *p;
    s16 *t;
    s32 n;
    MenuGlyphEntry *g;
    u32 i;
    u32 j;
    u32 k;
    u32 u;
    u32 v;
    load_font_texture();
    menu_font_glyph_data = load_disc_file("S18all04.fon");
    release_menu_font();
    for (i = 0; i < 2; i++) {
        menu_font_render_rects[i].set_render_rect(NULL, 0x208, 0x100, 0x100);
        set_texture_name(menu_font_texnames + i, menu_font_render_rects + i, i + 0xDCF28, 0x08800000);
    }
    load_texture_list(menu_font_texture_list);
    for (m = 0; m < 2; m++) {
        *(menu_font_glyph_pixel_buffers + m) = menu_font_texture_list[0].textures[m].texture->surface->header.pixels;
        clear_words(*(menu_font_glyph_pixel_buffers + m), 0x2000);
    }
    menu_font_palette = new s16[128];
    clear_words((u32 *)menu_font_palette, 0x40);
    sl_store_be16(&menu_font_palette[0], 0xFFF);
    sl_store_be16(&menu_font_palette[1], 0x3FFF);
    sl_store_be16(&menu_font_palette[2], 0x5FFF);
    sl_store_be16(&menu_font_palette[3], 0x7FFF);
    set_texture_list(menu_font_texture_list);
    for (i = 0; i < 2; i++) {
        set_context_texture_palette_bank(i, 0);
    }
    g = new MenuGlyphEntry[288];
    menu_font_glyph_table = g;
    for (i = 0; i < 2; i++) {
        v = 0;
        for (j = 0; j < 12; j++) {
            u = 0;
            for (k = 0; k < 12; k++) {
                g->code = 0x2EF;
                g->width = 9;
                g->epoch = 0xF0;
                g->page = i;
                g->x = u;
                g->y = v;
                g++;
                u += 20;
            }
            v += 20;
        }
    }
    menu_font_upload_epoch = 0;
    menu_font_upload_flags = 3;
    menu_font_object = new TNECFontEORFunction();
}
