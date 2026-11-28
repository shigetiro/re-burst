// sonar-override: psov3 .text:0x803C48C8 portability
// An ADX header's magic number, header offset and high-pass cutoff, in place in the file's data, big-endian. The
// cutoff sets the decoder's predictor coefficients. The importer copies ADX files as they are on the disc, so each
// 16-bit field is read big-endian here, as the console read it.
#include <sonar/endian.h>

s32 adx_parse_header_cutoff(u8 *hdr, s32 size, u16 *cutoff) {
    AdxHeader *h = (AdxHeader *)hdr;
    if (size < 0x12) {
        return -1;
    }
    if (sl_load_be16(&h->magic) != 0x8000) {
        return -2;
    }
    if ((s16)sl_load_be16(&h->header_offset) < 0xE) {
        return -1;
    }
    *cutoff = sl_load_be16(&h->cutoff);
    return 0;
}
