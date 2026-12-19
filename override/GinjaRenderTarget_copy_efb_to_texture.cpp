// sonar-override: psov3 .text:0x8029F5F8 seam
// The floor reflection's copy (TFloorReflection::render_shadows, after its mirrored layers): the console copies the
// frame's 640x480 so far, the mirrored scene, into the render target's texture as RGB565 and clears it to the copy's
// clear, colour and depth (GXSetZMode's update on), before the scene proper is drawn; its floors project the copy
// (setup_projection_texture). The copy goes to the view's seam (preburst_view_capture) with its clear, which records
// it at once and draws the 3D after it in a view of its own. The depth mode goes to the draws' state
// (preburst_draw_depth) and the copy's clear, GXSetCopyClear's colour and depth, to the video seam
// (preburst_copy_clear_set). GXSetTexCopySrc and GXSetTexCopyDst are the capture's own arguments; GXPixModeSync, a
// token that waits for the copy's end, has no host state: core's copy runs in the frame's order. Nothing retires it:
// it is the floor reflection's seam.
#include "preburst_seam.h"

inline void GinjaRenderTarget::copy_efb_to_texture() {
    preburst_draw_depth(GX_FALSE, GX_ALWAYS, GX_TRUE);
    preburst_copy_clear_set(0, 0, 0, 0, GX_MAX_Z24);
    preburst_view_capture_wide(texture_list.textures->texture->surface->header.pixels, 640, 480, GX_TF_RGB565,
                               GX_TRUE);
}
