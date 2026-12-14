// sonar-override: psov3 .text:0x80307FAC seam
// Progressive scan turned on: the game's lines, the mode the SDK's GXNtsc480Prog as the video seam gives it
// (seam/video.c), the same object the game's mode and VIConfigure take.
#include "preburst_seam.h"

void TAdVIConfigGC::enable_progressive_mode() {
    OSSetProgressiveMode(OS_PROGRESSIVE_MODE_ON);
    active_gx_render_mode = (GXRenderModeObj *)preburst_render_mode(PREBURST_RENDER_MODE_NTSC_480_PROG);
    VIConfigure(active_gx_render_mode);
    VIFlush();
    VIWaitForRetrace();
    VIWaitForRetrace();
}
