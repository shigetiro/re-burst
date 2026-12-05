// sonar-override: psov3 .text:0x8029ACF8 seam
// The character creation's wall, the game's lines, marked as a backdrop (seam/screen.c, preburst_draw_kind): kept at
// the frame's height in the display's middle, not at the UI scale, as the menus' art is. Its honeycomb is a pattern of
// its own period, 384 columns: sprites 10 and 11 at 0 and 384, sprites 12 to 15 between them at 256, which a copy at
// the frame's width would break. So on a display wider than the console's frame the wall draws its own sprites again
// at each period over across the frame's columns the display shows (preburst_draw_backdrop_columns), as the console
// would on a wider screen; the console's eight are drawn first, as the game draws them. Its two gradient strips are a
// backdrop whose edges' colour fills the display's sides (PREBURST_KIND_BACKDROP_HELD): the right strip, near-opaque to
// the frame's right edge, reaches the display's, and the left strip, which reaches neither edge, is placed as before.
// The wall's own: no other screen draws a pattern of this period.
#include "preburst_seam.h"

// The honeycomb's period in the frame's columns, and the widths of sprites 10 and 11 and of sprites 12 to 15.
static const f32 wall_period = 384.0f;
static const f32 wall_wide = 256.0f;
static const f32 wall_narrow = 128.0f;

// The period column lies in, rounded down.
static s32 wall_period_of(f32 column) {
    s32 k = (s32)(column / wall_period);
    if ((f32)k * wall_period > column)
        k--;
    return k;
}

void TChCrEffWall::render() {
    ColorLineList args;
    s32 i;
    set_depth_buffer_settings_1();
    const int32_t kind_was = preburst_draw_kind(PREBURST_KIND_BACKDROP);
    for (i = 0; i < ARRAY_COUNT(creation_effwall_sprite_position_table); i++) {
        draw_default_sprite(i + 10, &creation_effwall_sprite_position_table[i], -9935.0f);
    }
    for (i = 0; i < 2; i++) {
        draw_default_sprite(i + 10, &creation_effwall_sprite_size_table[i], -9935.0f);
    }
    // The periods over: sprites 10 and 11 at each but the console's two, 0 and 384, and sprites 12 to 15 at each but
    // the console's first, each where the display shows it.
    f32 columns[2];
    preburst_draw_backdrop_columns(columns);
    if (columns[0] < 0.0f || columns[1] > 640.0f) {
        const s32 first = wall_period_of(columns[0]);
        const s32 last = wall_period_of(columns[1]);
        for (s32 k = first; k <= last; k++) {
            const f32 x = wall_period * (f32)k;
            if (k != 0 && k != 1 && x < columns[1] && x + wall_wide > columns[0]) {
                for (i = 0; i < 2; i++) {
                    const vec2f at = {x, creation_effwall_sprite_position_table[i].y};
                    draw_default_sprite(i + 10, &at, -9935.0f);
                }
            }
            if (k != 0 && x + wall_wide < columns[1] && x + wall_wide + wall_narrow > columns[0]) {
                for (i = 2; i < ARRAY_COUNT(creation_effwall_sprite_position_table); i++) {
                    const vec2f at = {x + creation_effwall_sprite_position_table[i].x,
                                      creation_effwall_sprite_position_table[i].y};
                    draw_default_sprite(i + 10, &at, -9935.0f);
                }
            }
        }
    }
    TCameraCtrl::restore_full_screen_view();
    preburst_draw_kind(PREBURST_KIND_BACKDROP_HELD);
    args.colors = chcr_eff_wall_gradient_table;
    args.tex = 0;
    args.count = 4;
    args.verts = chcr_eff_wall_left_strip;
    args.draw_strip_swap_color(4, 6, -9934.0f);
    args.colors = chcr_eff_wall_right_gradient_table;
    args.verts = chcr_eff_wall_right_strip;
    args.draw_strip_swap_color(4, 6, -9934.0f);
    preburst_draw_kind(kind_was);
    TCameraCtrl::restore_saved_view();
    restore_saved_depth_alpha_state();
}
