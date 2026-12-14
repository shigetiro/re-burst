// sonar-override: psov3 .text:0x8029BD98 seam
// The menus' animated transition light rays, marked as a feathered backdrop (seam/screen.c, preburst_draw_kind): kept
// at the frame's height in the display's middle regardless of UI scale, and mirrored at 1:1 resolution with smooth
// cosine alpha feathering across a wider display's wings.
#include "preburst_seam.h"

void TAdRayGC::render() {
    if (TMainTask::get_render_pass() != 1) {
        const int32_t kind_was = preburst_draw_kind(PREBURST_KIND_BACKDROP_FEATHERED);
        set_color_blending_mode(0, 8);
        set_color_blending_mode(1, 10);
        switch (state) {
        case STATE_LEFT:
            draw_ray_quads(frames, -1, SIDE_LEFT);
            break;
        case STATE_BOTH:
            draw_ray_quads(frames, -1, SIDE_LEFT);
            draw_ray_quads(frames - 13, -1, SIDE_RIGHT);
            break;
        case STATE_RIGHT:
            draw_ray_quads(frames - 13, -1, SIDE_RIGHT);
            break;
        }
        preburst_draw_kind(kind_was);
        set_color_blending_mode(0, 8);
        set_color_blending_mode(1, 6);
    }
}
