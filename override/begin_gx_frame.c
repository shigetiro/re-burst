// sonar-override: psov3 .text:0x803DCDFC seam
// The frame's begin: it begins the port's frame (seam/frame.c), then runs the game's lines, its viewport recorded for
// the draws (seam/screen.c) as well. The jitter of field rendering moves no line of the host's progressive frame.
#include "preburst_seam.h"

void begin_gx_frame(void) {
    GXRenderModeObj *rmode = active_gx_render_mode;
    preburst_frame_begin();
    if (rmode->field_rendering) {
        GXSetViewportJitter(0.0f, 0.0f, rmode->fbWidth, rmode->efbHeight, 0.0f, 1.0f, VIGetNextField());
    } else {
        GXSetViewport(0.0f, 0.0f, rmode->fbWidth, rmode->efbHeight, 0.0f, 1.0f);
    }
    preburst_draw_viewport(0.0f, 0.0f, rmode->fbWidth, rmode->efbHeight, 0.0f, 1.0f);
    GXInvalidateVtxCache();
    GXInvalidateTexAll();
}
