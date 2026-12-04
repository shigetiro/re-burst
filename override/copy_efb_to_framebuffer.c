// sonar-override: psov3 .text:0x803DCEC8 seam
// The copy to the display, which ends the game's frame: the game's depth recorded for the draws (seam/screen.c), then
// the port's frame submitted (seam/frame.c) in place of the copy and the wait for GX's FIFO to drain: the frame's seam
// submits the frame before it returns, and the next frame begins cleared to the copy clear. GXSetColorUpdate(GX_TRUE)
// goes too: nothing in the game turns the color update off, and the draws always write color.
#include "preburst_seam.h"

void copy_efb_to_framebuffer(void) {
    preburst_draw_depth(GX_TRUE, GX_LEQUAL, GX_TRUE);
    preburst_frame_end();
}
