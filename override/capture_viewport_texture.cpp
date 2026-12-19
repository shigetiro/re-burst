// sonar-override: psov3 .text:0x8008453C seam
// The scene's capture, which the telepipe and the refractions read through their second TEV stage: the console copies
// the frame's 640x480 so far into the shared capture texture (GXCopyTex), clearing it with the copy's clear color and
// depth where asked. The copy goes to the view's seam (preburst_view_capture), which records it on the host's frame
// before the scene's later draws, at the first draw that reads the texture or at once when it clears. The copy's clear,
// GXSetCopyClear's color and depth, goes to the video seam (preburst_copy_clear_set). Nothing retires it: it is the
// capture's seam.
#include "preburst_seam.h"

void capture_viewport_texture() {
    if (!(camera_capture_flags & CAPTURE_LIVE_VIEW_RENDERING)) {
        preburst_copy_clear_set(0, 0, 0, 0, GX_MAX_Z24);
        preburst_view_capture_wide(shared_capture_texture_list.textures->texture->surface->header.pixels, 640, 480,
                                   GX_TF_RGB565, (camera_capture_flags & CAPTURE_CLEAR_ON_COPY) != 0);
    }
}
