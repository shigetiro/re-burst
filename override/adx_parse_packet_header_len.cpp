// sonar-override: psov3 .text:0x803C46A4 portability
// An ADX footer's type, 0x8001, and its length, in place in the stream's data, big-endian as in the file: the
// joins of seamless streams (adxt_trap_end_update) read them to find where one stream ends. The importer copies ADX
// files as they are on the disc, so both 16-bit fields are read big-endian here, as the console read them.
#include <sonar/endian.h>

s32 adx_parse_packet_header_len(u8 *hdr, s32 size, s16 *out) {
    AdxPacketHeader *p = (AdxPacketHeader *)hdr;
    if (size < 0x10) {
        return -1;
    }
    if (sl_load_be16(&p->type) != 0x8001) {
        return -2;
    }
    *out = (s16)sl_load_be16(&p->len) + 4;
    return 0;
}
