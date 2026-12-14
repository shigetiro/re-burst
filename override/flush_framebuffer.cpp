// sonar-override: psov3 .text:0x80143D14 seam
// A movie's frame converted into the capture texture: the game's lines, the texture's size the video seam's
// (seam/video.c), as GXGetTexBufferSize computes it for RGBA8.
#include "preburst_seam.h"

void flush_framebuffer(MovieState *movie, MwsfdPly *ply, MovieFrameInfo *frame) {
    mwPlyFxSetOutBufSize_hook(ply, 640, 480);
    mwPlyFxCnvFrmARGB8888_hook(ply, frame, get_capture_texture_pixels());
    DCFlushRangeNoSync(get_capture_texture_pixels(), preburst_texture_buffer_size(640, 480, GX_TF_RGBA8, GX_FALSE, 0));
}
