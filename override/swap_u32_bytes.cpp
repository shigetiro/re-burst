// sonar-override: psov3 .text:0x803DAF30 portability
// The game's swap of a GVPL palette's little-endian tag and size, as bswap_32.cpp says: the identity on a
// little-endian host.
#include <sonar/endian.h>

void swap_u32_bytes(u32 *word) {
    *word = sl_load_le32(word);
}
