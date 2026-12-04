// sonar-override: psov3 .text:0x803E37A8 seam
// A chunk's material color: the game's lines, the color written to both of channel 0's material registers by the
// lights' seam (seam/lights.c), as GXSetChanMatColor writes it.
#include "preburst_seam.h"

void submit_chunk_material_color(s32 type, s16* data) {
    NJS_ARGB add;
    GXColor color;
    GXColor fallback = {0, 0, 0, 0x7F};
    GXColor converted;
    GXColor convertedAdd;
    if ((u32)(((u8)type-0x10)&1)!=0U) {
        s16 gb=data[0],ar=data[1];
        color.a=(ar>>8)&255;
        color.r=(u8)ar;
        color.g=(gb>>8)&255;
        color.b=(u8)gb;
        if ((u32)(model_render_flags&0x10)!=0U) {
            convert_color_f32_to_u8(&model_material_color,&converted);
            preburst_channel_material(GX_COLOR0A0, converted.r, converted.g, converted.b, converted.a);
        } else if ((u32)(model_render_flags&0x20)!=0U) {
            convert_color_u8_to_f32(&color,&add);
            add.a+=model_material_color.a;
            add.r+=model_material_color.r;
            add.g+=model_material_color.g;
            add.b+=model_material_color.b;
            convert_color_f32_to_u8(&add,&convertedAdd);
            preburst_channel_material(GX_COLOR0A0, convertedAdd.r, convertedAdd.g, convertedAdd.b, convertedAdd.a);
        } else preburst_channel_material(GX_COLOR0A0, color.r, color.g, color.b, color.a);
    }
    if ((u32)(ginja_draw_flags&2)!=0U) preburst_channel_material(GX_COLOR0A0, fallback.r, fallback.g, fallback.b, fallback.a);
}
