// sonar-override: psov3 .text:0x803C3B68 portability
// The first 16 bits of a stream's header, in place in the stream's data: ADX's 0x8000, which ADX files keep
// big-endian as the console's CPU read them. The importer copies ADX and ACX files as they are on the disc
// (sonarlib's docs/porting.md, Data), so the magic number is read big-endian here, as the console read it.
#include <sonar/endian.h>

s32 adxb_decode_header(AdxbDecoder *adxb, u8 *hdr, s32 size) {
    if (sl_load_be16(hdr) == 0x8000) {
        return ADXB_DecodeHeaderAdx(adxb, hdr, size);
    }
    if (adxb_is_spsd_header(hdr) != 0) {
        return adxb_decode_header_spsd(adxb, hdr, size);
    }
    if (adxb_is_wav_header(hdr) != 0) {
        return adxb_decode_header_wav(adxb, hdr, size);
    }
    if (adxb_is_aiff_header(hdr) != 0) {
        return adxb_decode_header_aiff(adxb, hdr, size);
    }
    if (adxb_is_au_header(hdr) != 0) {
        return adxb_decode_header_au(adxb, hdr, size);
    }
    return 0;
}
