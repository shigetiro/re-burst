// sonar-override: psov3 .text:0x8007C0CC portability
// The cipher of quest downloads and saves that subtracts: each 32-bit word of the buffer taken from the next sample.
// The console reads and writes the words in its CPU's order, big-endian, as xor_buffer does
// (override/SubtractiveRng_xor_buffer.cpp), so the host does too, and the same plain bytes give the console's.
#include <sonar/endian.h>

void SubtractiveRng::apply_rng_cipher(void *buffer, s32 len) {
    u8 *data = (u8 *)buffer;
    s32 i;
    s32 n = (len + 3) / 4;
    for (i = 0; i < n; i++) {
        sl_store_be32(data + i * 4, next() - sl_load_be32(data + i * 4));
    }
}
