// sonar-override: psov3 .text:0x803DB9A0 seam
// A Ginja material's color: the game's lines, the color written to both of channel 0's material registers by the
// lights' seam (seam/lights.c), as GXSetChanMatColor writes it.
#include "preburst_seam.h"

void set_ginja_material_color(u32 v, u32 changed) {
    GXColor fallback = {0, 0, 0, 0x7F};
    GXColor *mat;
    NJS_ARGB add;
    GXColor converted;
    GXColor convertedAdd;
    (mat = &ginja_material_cache.material_color)->r = (v & 0xFF000000) >> 24;
    ginja_material_cache.material_color.g = (v & 0xFF0000) >> 16;
    ginja_material_cache.material_color.b = (v & 0xFF00) >> 8;
    ginja_material_cache.material_color.a = v & 0xFF;
    if ((u32) (ginja_draw_flags & 2) != 0U) {
        preburst_channel_material(GX_COLOR0A0, fallback.r, fallback.g, fallback.b, fallback.a);
    } else if ((u32) (model_render_flags & 0x10) != 0U) {
        convert_color_f32_to_u8(&model_material_color, &converted);
        preburst_channel_material(GX_COLOR0A0, converted.r, converted.g, converted.b, converted.a);
    } else if ((u32) (model_render_flags & 0x20) != 0U) {
        convert_color_u8_to_f32(mat, &add);
        add.a += model_material_color.a;
        add.r += model_material_color.r;
        add.g += model_material_color.g;
        add.b += model_material_color.b;
        convert_color_f32_to_u8(&add, &convertedAdd);
        preburst_channel_material(GX_COLOR0A0, convertedAdd.r, convertedAdd.g, convertedAdd.b, convertedAdd.a);
    } else {
        preburst_channel_material(GX_COLOR0A0, mat->r, mat->g, mat->b, mat->a);
    }
}
