// sonar-override: psov3 .text:0x803DD0D8 seam
// GX's set-up for the display at boot: the game's lines, GXInit's resets made by the system's seam (seam/video.c) and
// the viewport and scissor set in the draws' state (seam/screen.c). The port has no FIFO, display copy, EFB format or
// TMEM, so the lines that set them go: the FIFO's objects stay NULL, which nothing reads; the copy's source,
// destination, scale and filter, and the copy that clears the display at boot, are the frame's (seam/frame.c), which
// clears each frame to the copy clear and submits it to sonarlib's render module, whose targets' formats are the
// host's; and the palettes' TMEM regions and their callback go with TMEM, since the textures' seam keeps each palette
// by its name (seam/texture.c). gx_tlut_region_table and get_tlut_region stay the game's, unread.
#include "preburst_seam.h"

void init_gx_display(void) {
    preburst_system_init();
    gx_default_fifo = gx_active_fifo = NULL;
    preburst_draw_viewport(0.0f, 0.0f, active_gx_render_mode->fbWidth, active_gx_render_mode->efbHeight, 0.0f, 1.0f);
    preburst_draw_scissor(0, 0, active_gx_render_mode->fbWidth, active_gx_render_mode->efbHeight);
}
