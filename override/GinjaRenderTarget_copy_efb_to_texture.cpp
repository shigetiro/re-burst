// sonar-override: psov3 .text:0x8029F5F8 seam
// The floor reflection's copy (TFloorReflection::render_shadows, after its mirrored layers): the console copies the
// frame's 640x480 so far, the mirrored scene, into the render target's texture as RGB565 and clears it to the copy's
// clear, colour and depth (GXSetZMode's update on), before the scene proper is drawn; its floors project the copy
// (setup_projection_texture). The copy goes to the view's seam (preburst_view_capture) with its clear, which records
// it at once and draws the 3D after it in a view of its own. GXSetCopyClear is kept: the clear's colour and depth are
// the video seam's (preburst_copy_clear). GXSetZMode stays the game's: the draws after it set their own depth through
// their seams. Nothing retires it: it is the floor reflection's seam.
#include "preburst_seam.h"

inline void GinjaRenderTarget::copy_efb_to_texture() {
    GXColor clear_color = {0, 0, 0, 0};
    GXSetZMode(GX_FALSE, GX_ALWAYS, GX_TRUE);
    GXSetCopyClear(clear_color, 0xFFFFFF);
    preburst_view_capture(texture_list.textures->texture->surface->header.pixels, 640, 480, GX_TF_RGB565, 1);
}
