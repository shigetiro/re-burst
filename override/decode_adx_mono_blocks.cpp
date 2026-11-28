// sonar-override: psov3 .text:0x803C512C portability
// Decodes an ADX stream's mono frames. Each frame of 18 bytes opens with its scale, 16 bits in place in the stream's
// data, big-endian as the importer copied it from the disc; a scale with its top bit set is the stream's end. The
// scale is read big-endian here, as the console read it; the rest of the frame is bytes.
#include <sonar/endian.h>

s32 decode_adx_mono_blocks(s8 *src, s32 nblk, s16 *out, s16 *dly, s16 k0, s16 k1) {
    AdxFrame *frame;
    s32 i;
    s32 j;
    s32 d1;
    s32 d2;
    s32 scale;
    s32 b;
    s32 v;

    d1 = dly[0];
    d2 = dly[1];
    for (i = 0; i < nblk; i++) {
        frame = (AdxFrame *)src;
        if ((s16)sl_load_be16(&frame->scale) & 0x8000) {
            return i;
        }
        scale = ((s16)sl_load_be16(&frame->scale) & 0x1FFF) + 1;
        src += 2;
        for (j = 0; j < 16; j++) {
            b = *src;
            src++;
            v = (b >> 4) * scale + ((k0 * d1 + k1 * d2) >> 12);
            ADX_CLIP16(v);
            out[0] = v;
            d2 = d1;
            d1 = v;
            b = adx_signed_nibbles[b & 0xF];
            v = b * scale + ((k0 * d1 + k1 * d2) >> 12);
            ADX_CLIP16(v);
            out[1] = v;
            d2 = d1;
            d1 = v;
            out += 2;
        }
    }
    dly[0] = d1;
    dly[1] = d2;
    return nblk;
}
