// sonar-override: psov3 .text:0x803F7388 portability
// A 16-byte block of the network configuration's payload, the card's bytes, which the console's cipher reads and
// writes as four big-endian words. On a little-endian host the copies would take them as other words and a file the
// console wrote would decode to other text, so the words are loaded and stored big-endian; the rounds are the game's.
// Retired when the decomp reads and writes the block's words by value (sl_load_be32 and sl_store_be32,
// pso-decomp-puns-e8000a1d.md). Everything else is the game's.
#include <sonar/endian.h>

void decrypt_network_info_cipher_block(u32 *key, NetworkInfoCipherBlock *src, NetworkInfoCipherBlock *dst) {
    u32 block[4];
    s32 i;
    for (i = 0; i < 4; i++) {
        block[i] = sl_load_be32(src->b + i * 4);
    }
    for (i = 4; i > 0; i--) {
        decrypt_network_info_cipher_round(key + (i - 1) * 4 + 1, block);
    }
    for (i = 0; i < 4; i++) {
        sl_store_be32(dst->b + i * 4, block[i]);
    }
}
