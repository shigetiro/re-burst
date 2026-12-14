// sonar-override: psov3 .text:0x8000FA00 seam
// The lighting's defaults at boot: the game's lines, the default light written into its object and loaded, and
// channel 0's colors written, by the lights' seam (seam/lights.c) as GXInitLight*, GXLoadLightObjImm and
// GXSetChanAmbColor and GXSetChanMatColor do, and the copy's clear set by the video seam (seam/video.c) as
// GXSetCopyClear sets it. The two copies that clear the boot's display and draw frame buffers go: the port has no
// display copy, and its first frame begins cleared to the copy clear (seam/frame.c).
#include "preburst_seam.h"

void init_gx_lighting_defaults(void) {
    GXColor ambient = { 0x20, 0x20, 0x20, 0xFF };
    GXColor material = { 0xFF, 0xFF, 0xFF, 0xFF };
    GXColor light = { 0xFF, 0xFF, 0xFF, 0xFF };
    GXColor clear = { 0x00, 0x00, 0x00, 0x00 };

    preburst_copy_clear_set(clear.r, clear.g, clear.b, clear.a, 0xFFFFFF);
    preburst_light_position(gx_default_light_obj, 0.0f, 10000.0f, 0.0f);
    preburst_light_color(gx_default_light_obj, light.r, light.g, light.b, light.a);
    preburst_light_load(gx_default_light_obj, GX_LIGHT0);
    preburst_channel_ambient(GX_COLOR0, ambient.r, ambient.g, ambient.b, ambient.a);
    preburst_channel_ambient(GX_ALPHA0, light.r, light.g, light.b, light.a);
    preburst_channel_material(GX_COLOR0A0, material.r, material.g, material.b, material.a);
    set_cull_none();
}
