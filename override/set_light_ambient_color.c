// sonar-override: psov3 .text:0x803DF268 seam
// The ambient color: the game's lines, the color written to both of channel 0's ambient registers by the lights'
// seam (seam/lights.c), as GXSetChanAmbColor writes it.
#include "preburst_seam.h"

void set_light_ambient_color(f32 r, f32 g, f32 b) {
    GXColor c;
    if (r >= 1.0f) {
        r = 1.0f;
    }
    if (g >= 1.0f) {
        g = 1.0f;
    }
    if (b >= 1.0f) {
        b = 1.0f;
    }
    c.r = (u8)(255.0f * r);
    c.g = (u8)(255.0f * g);
    c.b = (u8)(255.0f * b);
    c.a = 0xFF;
    preburst_channel_ambient(GX_COLOR0A0, c.r, c.g, c.b, c.a);
}
