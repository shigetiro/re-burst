// sonar-override: psov3 .text:0x801E3CF0 portability
// The game's swap of Ninja's little-endian chunk tags and sizes, as bswap_32.cpp says: the identity on a little-endian
// host. bswap32_value, which turns a tag back to compare it, swaps a value whatever the host and keeps the game's.
#include <sonar/endian.h>

void bswap_u32_in_place(u32 *p) {
    *p = sl_load_le32(p);
}
