// sonar-override: psov3 .text:0x8001C5C4 seam
// A plate the game draws over the whole frame, opaque, in eight tiles (draw_title_background_quads' mode 0): the
// boot's logos' plates, SEGA's, Sonic Team's and the middleware's, each one colour at its edges with its logo in the
// middle, and the title's art, which its override marks as its own kind and which is drawn as it marks it.
// A logo's plate is drawn as the game's 2D, at the UI scale in the display's middle like the text, and behind it the
// colour of its top left texel fills the display: a quad of the frame at that one texel, a little farther than the
// plate, marked as a backdrop whose edges' colour fills the display's sides (seam/screen.c, preburst_draw_kind,
// PREBURST_KIND_BACKDROP_HELD). So on a display of any shape and at any UI scale the plate's colour reaches the
// display's edges and its logo shows once, at the UI scale. On the 4:3 frame at the UI scale of 100 the plate covers
// the quad, so the frame is as before.
// The plate's tiles reach row 512, past the frame, and its rows from 480 on are dark: the console's frame hides them,
// but below the UI scale of 100 the plate's bottom shows on the display, so its tiles are drawn to row 480 and sample
// no lower than row 479's middle, and no dark line edges the plate.
#include "preburst_seam.h"

void render_logo_with_default(NJS_TEXLIST *texture_list, int tex_base, int color, f32 depth) {
    const int32_t kind_was = preburst_draw_kind(PREBURST_KIND_BACKDROP_HELD);
    if (kind_was != 0) {
        preburst_draw_kind(kind_was);
        draw_title_background_quads(texture_list, tex_base, color, 0, depth);
        return;
    }
    int corner = 0;
    for (int i = 0; i < ARRAY_COUNT(title_background_tiles); i++)
        if (title_background_tiles[i].x == 0 && title_background_tiles[i].y == 0)
            corner = i;
    const f32 u = 0.5f / (f32)title_background_tiles[corner].w;
    const f32 v = 0.5f / (f32)title_background_tiles[corner].h;
    f32 q[8] = {0.0f, 0.0f, 640.0f, 480.0f, u, v, u, v};
    begin_screen_draw(0);
    set_texture_list(texture_list);
    set_draw_texture_and_color(tex_base + title_background_tiles[corner].tex, color);
    draw_textured_quad_at_depth(q, -1.0f / (depth * 1.01f));
    end_screen_draw();
    preburst_draw_kind(kind_was);
    if (preburst_draw_middle_ui_scale() >= 100) {
        draw_title_background_quads(texture_list, tex_base, color, 0, depth);
        return;
    }
    begin_screen_draw(0);
    set_texture_list(texture_list);
    for (int i = 0; i < ARRAY_COUNT(title_background_tiles); i++) {
        const TitleBackgroundTile &tile = title_background_tiles[i];
        if (tile.y >= 480)
            continue;
        set_draw_texture_and_color(tex_base + tile.tex, color);
        const bool cut = tile.y + tile.h > 480;
        f32 tile_q[8] = {(f32)tile.x, (f32)tile.y, (f32)(tile.x + tile.w), cut ? 480.0f : (f32)(tile.y + tile.h),
                         0.0f, 0.0f, 1.0f, cut ? (479.5f - (f32)tile.y) / (f32)tile.h : 1.0f};
        draw_textured_quad_at_depth(tile_q, -1.0f / depth);
    }
    end_screen_draw();
}
