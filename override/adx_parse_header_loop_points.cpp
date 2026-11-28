// sonar-override: psov3 .text:0x803C47F8 portability
// An ADX header's magic number, header offset and, from version 4, the four 16-bit samples at 0x18 that start the
// decoder's history, in place in the file's data, big-endian. The importer copies ADX files as they are on the disc,
// so each 16-bit field is read big-endian here, as the console read it.
#include <sonar/endian.h>

s32 adx_parse_header_loop_points(u8 *hdr, s32 size, u16 *out0, u16 *out1) {
    AdxHeader *h = (AdxHeader *)hdr;
    s32 err;
    u8 ver;
    if (size < 0x14) {
        err = -1;
    } else if (sl_load_be16(&h->magic) != 0x8000) {
        err = -2;
    } else if ((s16)sl_load_be16(&h->header_offset) < 0x10) {
        err = -1;
    } else {
        ver = h->version;
        err = 0;
    }
    if (err != 0) {
        return -1;
    }
    if (ver >= 4U) {
        if (size < 0x20) {
            return -1;
        }
        if (sl_load_be16(&h->magic) != 0x8000) {
            return -2;
        }
        if ((s16)sl_load_be16(&h->header_offset) < 0x1C) {
            return -1;
        }
        out0[0] = sl_load_be16(&h->loop_points[0]);
        out1[0] = sl_load_be16(&h->loop_points[1]);
        out0[1] = sl_load_be16(&h->loop_points[2]);
        out1[1] = sl_load_be16(&h->loop_points[3]);
    } else {
        out0[0] = out1[0] = out0[1] = out1[1] = 0;
    }
    return 0;
}
