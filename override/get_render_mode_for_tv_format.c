// sonar-override: psov3 .text:0x803DD430 seam
// The render mode for the console's TV format: the game's lines, each mode the SDK's as the video seam gives it
// (seam/video.c) and adjusted for no overscan as GXAdjustForOverscan adjusts it.
#include "preburst_seam.h"

void get_render_mode_for_tv_format(GXRenderModeObj *render_mode, GXRenderModeObj *out) {
    switch (VIGetTvFormat()) {
    case VI_NTSC:
        render_mode = (GXRenderModeObj *)preburst_render_mode(PREBURST_RENDER_MODE_NTSC_480_INT_DF);
        break;
    case VI_PAL:
        render_mode = (GXRenderModeObj *)preburst_render_mode(PREBURST_RENDER_MODE_PAL_528_INT_DF);
        break;
    case VI_MPAL:
        render_mode = (GXRenderModeObj *)preburst_render_mode(PREBURST_RENDER_MODE_MPAL_480_INT_DF);
        break;
    default:
        OSPanic("gjSystem.c", 832, "invalid TV format\n");
        break;
    }
    preburst_adjust_for_overscan(render_mode, out, 0, 0);
}
