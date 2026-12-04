// sonar-override: psov3 .text:0x803DF394 seam
// A light's color: the game's lines, the color written into the game's light object by the lights' seam
// (seam/lights.c), as GXInitLightColor writes it.
#include "preburst_seam.h"

void set_gx_light_color(s32 light, f32 r, f32 g, f32 b) {
    GXColor c;
    assert_light_id(light);
    c.r = (u8)(255.0f * r);
    c.g = (u8)(255.0f * g);
    c.b = (u8)(255.0f * b);
    c.a = 0xFF;
    preburst_light_color(&gx_light_objects[light], c.r, c.g, c.b, c.a);
}
