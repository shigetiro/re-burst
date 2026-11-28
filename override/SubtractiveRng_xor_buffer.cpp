// sonar-override: psov3 .text:0x8007C378 portability
// The cipher of the game's encrypted files, quest downloads and saves: each 32-bit word of the buffer XORed with the
// next sample. The console reads and writes the words in its CPU's order, big-endian, so the encrypted bytes on its
// disc, card and wire are those words'. The host reads and writes them the same way, so the same plain bytes give
// the console's encrypted bytes, and the console's decrypt to its plain bytes.
#include <sonar/endian.h>

void SubtractiveRng::xor_buffer(void *buffer, s32 len) {
    u8 *data = (u8 *)buffer;
    s32 i;
    s32 n = (len + 3) / 4;
    for (i = 0; i < n; i++) {
        sl_store_be32(data + i * 4, sl_load_be32(data + i * 4) ^ next());
    }
}
