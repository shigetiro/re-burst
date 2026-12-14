// sonar-override: psov3 .text:0x801F84B8 portability
// A download file starts with the cipher's seed word and the file's CRC word, which the console stores and reads
// in its CPU's order, big-endian, as the cipher reads and writes the words after them
// (override/SubtractiveRng_xor_buffer.cpp). The host stores and reads them the same way, so the CRC runs over the
// console's bytes and the host's file is the console's. Retired when the decomp reads and writes the two words
// through a big-endian accessor (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
#include <sonar/endian.h>

s32 TQuestVmDownLoadServer::verify_checksum(const u8 *data, s32 size) {
    s32 crc;
    u32 *copy;
    s32 stored;
    copy = (u32 *)alloc(size);
    if (copy == 0) {
        return 0;
    }
    move_data(copy, data, size);
    // The word at +4 is the stored checksum: it must be zero while the CRC runs.
    stored = (s32)sl_load_be32(copy + 1);
    copy[1] = 0;
    crc = calc_download_crc32(copy, size);
    safe_free(copy);
    return stored == crc ? 1 : 0;
}
