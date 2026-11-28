// sonar-override: psov3 .text:0x801E3F08 portability
// The game's swap between little-endian data and the CPU's order, as bswap_16.cpp says: the identity on a
// little-endian host.
#include <sonar/endian.h>

void bswap_32(u32 *val) {
    *val = sl_load_le32(val);
}
