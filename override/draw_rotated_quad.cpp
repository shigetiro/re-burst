// sonar-override: psov3 .text:0x803DF00C portability
// The console's write-gather pipe is at 0xCC008000, which the host doesn't map. The SDK's GXWGFifo stands in for it
// on the host (types.h's AT_ADDRESS), as it does for every inline GX vertex call, until PSO's steps 15 and 17 draw
// through core.
void draw_rotated_quad(f32 *q) {
    f32 z = -1.0f / q[2];
    u32 color = (u32)constant_material_color;
    f32 y0, x0, u0, v0;
    f32 x1, y1, u1, v1;
    f32 x3, y3, u3, v3;
    GXBegin((GXPrimitive)0x80, (GXVtxFmt)4, 4);
    x0 = q[0] * z;
    y0 = q[1] * z;
    u0 = q[8];
    v0 = q[9];
    GXPosition3f32(x0, y0, z);
    GXColor1u32(color);
    GXTexCoord2f32(u0, v0);
    x1 = x0 + q[3] * z;
    y1 = y0 + q[4] * z;
    u1 = u0 + q[10];
    v1 = v0 + q[11];
    GXPosition3f32(x1, y1, z);
    GXColor1u32(color);
    GXTexCoord2f32(u1, v1);
    x1 = x1 + q[5] * z;
    y1 = y1 + q[6] * z;
    u1 = u1 + q[12];
    v1 = v1 + q[13];
    GXPosition3f32(x1, y1, z);
    GXColor1u32(color);
    GXTexCoord2f32(u1, v1);
    y3 = y0 + q[6] * z;
    x3 = x0 + q[5] * z;
    GXPosition3f32(x3, y3, z);
    GXColor1u32(color);
    v3 = v0 + q[13];
    u3 = u0 + q[12];
    GXTexCoord2f32(u3, v3);
}
