// sonar-override: psov3 .text:0x803C4C78 portability
// Decodes an ADX stream's stereo frames and mixes each pair of samples to one, which both outputs get. Each frame of
// 18 bytes opens with its scale, 16 bits in place in the stream's data, big-endian as the importer copied it from the
// disc; a scale with its top bit set is the stream's end. The scale is read big-endian here, as the console read it;
// the rest of the frame is bytes.
#include <sonar/endian.h>

s32 decode_adx_stereo_downmix(s8 *src, s32 nblk, s16 *outl, s16 *dlyl, s16 *outr, s16 *dlyr, s16 k0, s16 k1) {
    AdxFrame *frame;
    s32 l1;
    s32 i;
    s32 bl;
    s32 l2;
    s32 br;
    s32 v;
    s32 j;
    s32 r1;
    s32 r2;
    s32 scalel;
    s32 scaler;
    s32 n;

    l1 = dlyl[0];
    l2 = dlyl[1];
    r1 = dlyr[0];
    r2 = dlyr[1];
    n = nblk / 2;
    for (i = 0; i < n; i++) {
        frame = (AdxFrame *)src;
        if ((s16)sl_load_be16(&frame->scale) & 0x8000) {
            return i * 2;
        }
        scalel = ((s16)sl_load_be16(&frame->scale) & 0x1FFF) + 1;
        if ((s16)sl_load_be16(&frame[1].scale) & 0x8000) {
            return i * 2;
        }
        scaler = ((s16)sl_load_be16(&frame[1].scale) & 0x1FFF) + 1;
        src += 2;
        for (j = 0; j < 16; j++) {
            bl = src[0];
            br = src[18];
            src++;
            v = ((bl >> 4) * scalel) + ((k0 * l1 + k1 * l2) >> 12);
            ADX_CLIP16(v);
            l2 = l1;
            l1 = v;
            v = ((br >> 4) * scaler) + ((k0 * r1 + k1 * r2) >> 12);
            ADX_CLIP16(v);
            r2 = r1;
            r1 = v;
            v = (l1 + r1) * 7 / 10;
            ADX_CLIP16(v);
            outl[0] = outr[0] = v;
            bl = adx_signed_nibbles[bl & 0xF];
            br = adx_signed_nibbles[br & 0xF];
            v = (bl * scalel) + ((k0 * l1 + k1 * l2) >> 12);
            ADX_CLIP16(v);
            l2 = l1;
            l1 = v;
            v = (br * scaler) + ((k0 * r1 + k1 * r2) >> 12);
            ADX_CLIP16(v);
            r2 = r1;
            r1 = v;
            v = (l1 + r1) * 7 / 10;
            ADX_CLIP16(v);
            outl[1] = outr[1] = v;
            outl += 2;
            outr += 2;
        }
        src += 18;
    }
    dlyl[0] = l1;
    dlyl[1] = l2;
    dlyr[0] = r1;
    dlyr[1] = r2;
    return nblk;
}
