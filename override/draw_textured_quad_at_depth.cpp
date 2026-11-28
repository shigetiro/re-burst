// sonar-override: psov3 .text:0x803DEECC portability
// The console's write-gather pipe is at 0xCC008000, which the host doesn't map. The SDK's GXWGFifo stands in for it
// on the host (types.h's AT_ADDRESS), as it does for every inline GX vertex call, until PSO's steps 15 and 17 draw
// through core.
void draw_textured_quad_at_depth(f32 *q, f32 depth) {
    u32 color = (u32)constant_material_color;
    f32 z = -1.0f / depth;
    f32 x0 = q[0] * z;
    f32 x1 = q[2] * z;
    f32 y0 = q[1] * z;
    f32 y1 = q[3] * z;
    GXBegin((GXPrimitive)0x80, (GXVtxFmt)4, 4);
    GXPosition3f32(x0, y0, z);
    GXColor1u32(color);
    GXTexCoord2f32(q[4], q[5]);
    GXPosition3f32(x0, y1, z);
    GXColor1u32(color);
    GXTexCoord2f32(q[4], q[7]);
    GXPosition3f32(x1, y1, z);
    GXColor1u32(color);
    GXTexCoord2f32(q[6], q[7]);
    GXPosition3f32(x1, y0, z);
    GXColor1u32(color);
    GXTexCoord2f32(q[6], q[5]);
}
