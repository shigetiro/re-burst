// sonar-override: psov3 .text:0x801E2F44 seam
// The color the frame clears to: the game's lines, the copy's clear set by the video seam (seam/video.c), which the
// frame's seam clears each frame to, as GXSetCopyClear sets it.
#include "preburst_seam.h"

void set_copy_clear_color_argb(u32 argb, s32, s32) {
    GXColor c;
    c.a = argb >> 24;
    c.r = argb >> 16;
    c.g = argb >> 8;
    c.b = argb;
    preburst_copy_clear_set(c.r, c.g, c.b, c.a, GX_MAX_Z24);
}
