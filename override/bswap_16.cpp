// sonar-override: psov3 .text:0x801E3EFC portability
// The game's swap between little-endian data and the CPU's order (sonarlib's porting model, 64-bit and endianness):
// the wire's packets, the cipher's and the random generator's words, and the files Dreamcast left little-endian. The
// console's CPU is big-endian, so there it swaps; on a little-endian host the data is already in the CPU's order.
// The few swaps whose consumer is not the CPU take sl_bswap16 in their own overrides (TUdpSocket_open.cpp).
#include <sonar/endian.h>

void bswap_16(u16 *val) {
    *val = sl_load_le16(val);
}
