// sonar-override: psov3 .text:0x803DCDFC seam
// The frame's begin: it begins the port's frame (seam/frame.c), then the game's viewport, recorded for the draws
// (seam/screen.c). The jitter of field rendering moves no line of the host's progressive frame, and the host keeps no
// vertex or texture cache of GX's to invalidate.
#include "preburst_seam.h"

void begin_gx_frame(void) {
    GXRenderModeObj *rmode = active_gx_render_mode;
    preburst_frame_begin();
    preburst_draw_viewport(0.0f, 0.0f, rmode->fbWidth, rmode->efbHeight, 0.0f, 1.0f);
}
