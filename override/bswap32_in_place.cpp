// sonar-override: psov3 .text:0x803DDCE8 portability
// The game's swap of GVM's little-endian chunk tags and sizes, as bswap_32.cpp says: the identity on a little-endian
// host.
#include <sonar/endian.h>

void bswap32_in_place(u32 *p) {
    *p = sl_load_le32(p);
}
