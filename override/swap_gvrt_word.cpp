// sonar-override: psov3 .text:0x803D9C60 portability
// The game's swap of a GVR file's little-endian chunk tags and sizes, as bswap_32.cpp says: the identity on a
// little-endian host.
#include <sonar/endian.h>

void swap_gvrt_word(u32 *p) {
    *p = sl_load_le32(p);
}
