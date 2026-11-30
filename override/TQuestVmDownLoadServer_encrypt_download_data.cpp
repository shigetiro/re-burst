// sonar-override: psov3 .text:0x801F8694 portability
// A download file starts with the cipher's seed word and the file's CRC word, which the console stores and reads
// in its CPU's order, big-endian, as the cipher reads and writes the words after them
// (override/SubtractiveRng_xor_buffer.cpp). The host stores and reads them the same way, so the CRC runs over the
// console's bytes and the host's file is the console's. Retired when the decomp reads and writes the two words
// through a big-endian accessor (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
#include <sonar/endian.h>

void TQuestVmDownLoadServer::encrypt_download_data(u32 *data, s32 size) {
    u32 *body;
    void *src;
    void *dst;
    body = data + 1;
    u32 seed = quest_download_cipher_state.next();
    sl_store_be32(data, seed);
    *body = 0;
    sl_store_be32(body, (u32)calc_download_crc32(data, size));
    quest_download_cipher_state.set_seed(seed);
    quest_download_cipher_state.xor_buffer(body, (s32)((size - 4) & ~3));
    quest_download_cipher_state.set_seed(download_rng_seed_pair[0]);
    quest_download_cipher_state.apply_rng_cipher(data, size & ~3);
    src = alloc(size);
    dst = alloc(size);
    move_data(src, data, size);
    quest_download_cipher_state.set_seed(download_rng_seed_pair[1]);
    quest_download_cipher_state.make_shuffle();
    quest_download_cipher_state.permute_save_blocks((const u8*)src, (u8*)dst, (u32)size);
    move_data(data, dst, size);
    safe_free(dst);
    safe_free(src);
}
