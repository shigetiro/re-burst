// sonar-override: psov3 .text:0x8001CC28 enhancement
// The loading star's screen clamp (TLoadingCur::keep_on_screen): on the console, the bounds are hardcoded to the
// 4:3 overscan inset [30, 610] x [50, 430]. On a host display of any resolution or aspect ratio, use the live
// widened frame columns (preburst_draw_backdrop_columns, 320 +/- 320 * widening) and full vertical range [0, 480]
// with a small edge inset so the player-controlled star reaches every edge of the screen.
#include "preburst_seam.h"

s32 TLoadingCur::calc_clamp_offset(const f32 *screen, NJS_POINT2 *push) {
    f32 columns[2];
    preburst_draw_backdrop_columns(columns);
    const f32 margin = 12.0f;
    f32 min_x = columns[0] + margin;
    f32 max_x = columns[1] - margin;
    if (min_x > max_x) {
        min_x = 320.0f;
        max_x = 320.0f;
    }
    const f32 min_y = margin;
    const f32 max_y = 480.0f - margin;

    const f32 x = screen[0];
    if (x < min_x) {
        push->x = min_x - x;
    } else if (x > max_x) {
        push->x = max_x - x;
    } else {
        push->x = 0.0f;
    }

    const f32 y = screen[1];
    if (y < min_y) {
        push->y = min_y - y;
    } else if (y > max_y) {
        push->y = max_y - y;
    } else {
        push->y = 0.0f;
    }
    return (push->x != 0.0f || push->y != 0.0f) ? 1 : 0;
}
