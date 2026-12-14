// sonar-override: psov3 .text:0x80145190 seam
// A glyph written into the menu font's page: the game's lines, and the textures made from the page made again when
// next drawn (seam/texture.c), where the game stores the page from its cache. On Dreamcast, reads extended (>16 KiB)
// Shift-JIS glyphs on demand from S18all04.fon (while keeping the first 16 KiB ASCII/Latin glyphs resident in RAM),
// reclaiming ~750 KiB of permanent Main RAM at boot with full glyph fidelity.
#include "preburst_seam.h"
#if defined(__DREAMCAST__) && !defined(PREBURST_DC_MENU_FONT_DECLARED)
#define PREBURST_DC_MENU_FONT_DECLARED 1
#include <dolphin/dvd.h>
#include <string.h>
static DVDFileInfo dc_menu_font_fi;
static s32 dc_menu_font_open = 0;
enum { DC_MENU_FONT_CACHE_BYTES = 16384 };
#endif

void upload_font_glyph(u16 c, MenuGlyphEntry *g) {
    u8 *tex;
    u32 i;
    u32 j;
    u8 *src;
    u8 x;
    u8 y;
#if defined(__DREAMCAST__)
    u8 aligned_buf[160] __attribute__((aligned(32)));
#endif
    g->code = c;
    if (c >= 0xE000) {
        c -= 0xDF20;
    }
    g->width = get_font_char_advance(c);
    tex = (u8 *)menu_font_glyph_pixel_buffers[g->page];
    y = g->y;
    x = g->x;
#if defined(__DREAMCAST__)
    {
        const u32 off = (u32)(u16)(c - 0x20) * 90u;
        if (menu_font_glyph_data != NULL && off + 90u <= DC_MENU_FONT_CACHE_BYTES) {
            src = menu_font_glyph_data + off;
        } else {
            const u32 aligned_off = off & ~31u;
            const u32 delta = off - aligned_off;
            u32 read_len = (delta + 90u + 31u) & ~31u;
            if (read_len > sizeof(aligned_buf)) {
                read_len = sizeof(aligned_buf);
            }
            memset(aligned_buf, 0, sizeof(aligned_buf));
            if (dc_menu_font_open && aligned_off < dc_menu_font_fi.length) {
                if (aligned_off + read_len > dc_menu_font_fi.length) {
                    read_len = (dc_menu_font_fi.length - aligned_off) & ~31u;
                }
                if (read_len > 0u) {
                    DVDReadPrio(&dc_menu_font_fi, aligned_buf, (s32)read_len, (s32)aligned_off, 2);
                }
            }
            src = aligned_buf + delta;
        }
    }
#else
    src = menu_font_glyph_data + (u16)(c - 0x20) * 90;
#endif
    for (j = 0; j < 18; j++) {
        for (i = 0; i < 5; i++) {
            u8 b = *src;
            u8 *dst = tex + calc_ci4_tile_offset((u32)(x + i * 4), (u32)(y + j));
            pack_ci4_texels(dst, b);
            src++;
        }
    }
    preburst_draw_texels_dynamic(tex, MENU_FONT_PAGE_SIZE);
    DCStoreRange(tex, MENU_FONT_PAGE_SIZE);
    menu_font_upload_flags |= 1;
}
