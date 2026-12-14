// sonar-override: psov3 .text:0x80145804 portability
// The palette's four colors stored in the console's byte order, as GX reads a palette (init_and_load_tlut's seam takes
// TMEM's order), where the game's stores of each as a value leave the host's. Everything else is the game's.
#include <sonar/endian.h>
#if defined(__DREAMCAST__) && !defined(PREBURST_DC_MENU_FONT_DECLARED)
#define PREBURST_DC_MENU_FONT_DECLARED 1
#include <dolphin/dvd.h>
#include <string.h>
static DVDFileInfo dc_menu_font_fi;
static s32 dc_menu_font_open = 0;
enum { DC_MENU_FONT_CACHE_BYTES = 16384 };
#endif

void load_menu_font(void) {
    u32 m;
    MenuGlyphEntry *g;
    u32 i;
    u32 j;
    u32 k;
    u32 u;
    u32 v;
    load_font_texture();
#if defined(__DREAMCAST__)
    menu_font_glyph_data = (u8 *)xmalloc(DC_MENU_FONT_CACHE_BYTES);
    if (!dc_menu_font_open) {
        dc_menu_font_open = DVDOpen((char *)"S18all04.fon", &dc_menu_font_fi) ? 1 : 0;
    }
    if (menu_font_glyph_data != NULL) {
        if (!dc_menu_font_open ||
            DVDReadPrio(&dc_menu_font_fi, menu_font_glyph_data, DC_MENU_FONT_CACHE_BYTES, 0, 2) < 0) {
            memset(menu_font_glyph_data, 0, DC_MENU_FONT_CACHE_BYTES);
        }
    }
#else
    menu_font_glyph_data = load_disc_file("S18all04.fon");
#endif
    release_menu_font();
    for (i = 0; i < 2; i++) {
        set_render_rect(&menu_font_render_rects[i], NULL, 0x208, 256, 256);
        set_texture_name(menu_font_texnames + i, menu_font_render_rects + i, i + 0xDCF28, 0x08800000);
    }
    load_texture_list(menu_font_texture_list);
    for (m = 0; m < 2; m++) {
        menu_font_glyph_pixel_buffers[m] = menu_font_texture_list[0].textures[m].texture->surface->header.pixels;
        clear_words(menu_font_glyph_pixel_buffers[m], MENU_FONT_PAGE_SIZE / sizeof(u32));
    }
    menu_font_palette = new s16[MENU_FONT_PALETTE_ENTRIES];
    clear_words((u32 *)menu_font_palette, 64);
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
                g->epoch = 240;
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
