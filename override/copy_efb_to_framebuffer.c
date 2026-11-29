// sonar-override: psov3 .text:0x803DCEC8 seam
// The copy to the display, which ends the game's frame: the game's depth recorded for the draws (seam/screen.c), its
// other lines, then the port's frame submitted (seam/frame.c).
#include "preburst_seam.h"

void copy_efb_to_framebuffer(void) {
    preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_TRUE);
    GXSetColorUpdate(GX_TRUE);
    GXCopyDisp(video_current_framebuffer, GX_TRUE);
    GXDrawDone();
    preburst_frame_end();
}
