// sonar-override: psov3 .text:0x803DCEC8 seam
// The copy to the display, which ends the game's frame: the game's lines, then the port's frame submitted
// (seam/frame.c).
#include "osp_seam.h"

void copy_efb_to_framebuffer(void) {
    GXSetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
    GXSetColorUpdate(GX_TRUE);
    GXCopyDisp(video_current_framebuffer, GX_TRUE);
    GXDrawDone();
    osp_frame_end();
}
