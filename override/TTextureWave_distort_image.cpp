// sonar-override: psov3 .text:0x801E4BCC portability
// A texture wave's texels are the GVR's RGB5A3 halfwords, big-endian, and the texture it makes is handed to GX as the
// console's bytes (reload_texture_num, NJD_TEXATTR_TYPE_MEMORY), as the console's CPU read and wrote them. On the
// host each read as its bytes swapped, so | 0x8000 set the low byte's top bit and not the opaque flag, and each was
// written in the host's order. Here each texel is read and written big-endian; everything else is the game's.
// Retired by the decompilation reading and writing the texels as big-endian halfwords, if the function still matches.
#include <sonar/endian.h>

void TTextureWave::distort_image() {
    s32 y;
    u8 *dx;
    u8 *dy;
    u16 *image;
    u16 *out;
    s32 x;
    y = 0;
    out = output->texels;
    dx = reinterpret_cast<u8 *>(displacement);
    image = image_data->texels;
    dy = dx + height * width;
    for (; y < height; y++) {
        for (x = 0; x < width; x++) {
            s32 at = phase + x;
            u16 sx;
            u16 sy;
            u16 color;
            u8 ox;
            s32 idx;
            u8 oy;
            if (at >= width) {
                at -= width;
            }
            idx = at + y * width;
            ox = dx[idx];
            oy = dy[idx];
            sx = ox + x;
            if (sx >= width) {
                sx -= width;
            }
            sy = oy + y;
            if (sy >= height) {
                sy -= height;
            }
            color = sl_load_be16(&image[sx + sy * width]) | 0x8000;
            sl_store_be16(&out[calc_gx_tile_index(x, y, width)], color);
        }
    }
    reload_texture_num(0, output->texels, NJD_TEXATTR_TYPE_MEMORY, 0);
}
