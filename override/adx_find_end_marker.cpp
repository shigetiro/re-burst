// sonar-override: psov3 .text:0x803C4A00 portability
// The search of an ADX stream's data in place, past a footer, for the next stream's header: its magic number, the
// 16-bit 0x8000, at an even byte. adxt_trap_end_update makes it where one stream is joined to the next. The data is
// big-endian, as the importer copied it from the disc, so each 16-bit word is read big-endian here, as the console
// read it.
#include <sonar/endian.h>

s32 adx_find_end_marker(s16 *samples, s32 count, s16 *out_index) {
    s16 *p = samples;
    s32 i;
    s32 best = S32_MAX;
    for (i = 0; i < count - 1; i += 2, p++) {
        if ((s16)sl_load_be16(p) == (s16)0x8000) {
            best = (i < S32_MAX) ? i : S32_MAX;
            break;
        }
    }
    if (best != S32_MAX) {
        *out_index = best;
        return 0;
    }
    *out_index = 0;
    return -1;
}
