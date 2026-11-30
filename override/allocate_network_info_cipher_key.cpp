// sonar-override: psov3 .text:0x803F74CC portability
// The network configuration's cipher key: 16 bytes get_network_info_card_key builds from the card's serial number
// and unique code by value, which the console reads as four big-endian words into the key's first round. On a
// little-endian host the copy would read them as other words and the console's file would not decode, so the words
// are loaded big-endian; the later rounds' arithmetic is the game's. Retired when the decomp reads the key's words by
// value (sl_load_be32, pso-decomp-puns-e8000a1d.md). Everything else is the game's.
#include <sonar/endian.h>

u32 *allocate_network_info_cipher_key(u8 *key_data) {
    s32 i;
    u32 *b;
    u32 *a;
    s32 n;
    NetworkInfoCipherKey *slot;
    n = *network_info_cipher_pool_binding.pool >> 16;
    for (i = 0; i <= n; i++) {
        if (i == n) {
            return NULL;
        }
        if ((*network_info_cipher_pool_binding.pool & (1 << i)) == 0) {
            *network_info_cipher_pool_binding.pool |= 1 << i;
            break;
        }
    }
    slot = &((NetworkInfoCipherPoolView *)network_info_cipher_pool_binding.pool)->slots[i];
    slot->bit = 1 << i;
    for (n = 0; n < 4; n++) {
        slot->keys[0][n] = sl_load_be32(key_data + n * 4);
    }
    for (i = 0; i < 3; i++) {
        a = slot->keys[i];
        b = slot->keys[i + 1];
        b[1] = ~((a[1] + a[3]) >> 1) + ~((a[0] - a[2]) << 1);
        b[2] = ~((a[2] + a[3]) >> 1) + ~((a[0] - a[1]) << 1);
        b[3] = ~((a[1] + a[2]) >> 1) + ~((a[0] - a[3]) << 1);
        b[0] = ~((a[2] + a[0]) >> 1) + ~((a[1] - a[3]) << 1);
    }
    return &slot->bit;
}
