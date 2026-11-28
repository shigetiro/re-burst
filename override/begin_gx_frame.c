// sonar-override: psov3 .text:0x803DCDFC seam
// The frame's begin: it begins the port's frame (seam/frame.c), then runs the game's lines.
#include "osp_seam.h"

void begin_gx_frame(void) {
    GXRenderModeObj *rmode = active_gx_render_mode;
    osp_frame_begin();
    if (rmode->field_rendering) {
        GXSetViewportJitter(0.0f, 0.0f, rmode->fbWidth, rmode->efbHeight, 0.0f, 1.0f, VIGetNextField());
    } else {
        GXSetViewport(0.0f, 0.0f, rmode->fbWidth, rmode->efbHeight, 0.0f, 1.0f);
    }
    GXInvalidateVtxCache();
    GXInvalidateTexAll();
}
