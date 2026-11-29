// The game's functions whose results hang on the console's CPU order, with the port's overrides, against what its
// big-endian CPU gives (sonarlib's docs/porting.md, the Data row on a game's byte swaps): the swaps between
// little-endian data and the CPU, a GVM header read through TLanguage, and the two ciphers over 32-bit words.
#include "types.h"
#include "pso/render/psoLoadTexture.h"
#include "pso/system/SubtractiveRng.h"
#include "pso/system/TLanguage.h"
#include "pso/system/byteswap.h"

#include <sonar/endian.h>

#include <cstdio>
#include <cstring>

// psoLoadTexture.cpp's, which no header of the decompilation declares.
extern u8* language_read_cursor;

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("game_byte_order.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

const u32 seed = 0x1234ABCD;
const u8 plain[16] = {'O', 'S', 'P', ' ', 0x01, 0x02, 0x03, 0x04, 0xF0, 0xE1, 0xD2, 0xC3, 0x00, 0x00, 0x00, 0x80};

// Little-endian data in memory, swapped to the CPU's order: its values.
void swaps() {
    const u8 le16[2] = {0x34, 0x12};
    u16 v16;
    std::memcpy(&v16, le16, 2);
    bswap_16(&v16);
    CHECK(v16 == 0x1234);
    const u8 le32[4] = {0x78, 0x56, 0x34, 0x12};
    u32 v32;
    std::memcpy(&v32, le32, 4);
    bswap_32(&v32);
    CHECK(v32 == 0x12345678);
}

// The header's fields big-endian, as the console's swaps of its little-endian reads give them.
void gvm_header() {
    u8 file[12] = {'G', 'V', 'M', 'H', 0x12, 0x34, 0x56, 0x78, 0x80, 0x01, 0x00, 0x05};
    GvmFileHeader header;
    std::memset(&header, 0, sizeof(header));
    CHECK(TLanguage::read_file_header(file, &header) == 5);
    CHECK(std::memcmp(header.magic, "GVMH", 4) == 0);
    CHECK(header.size == 0x12345678);
    CHECK(header.flags == 0x8001);
    CHECK(header.count == 5);
    CHECK(language_read_cursor == file + 12);
}

// Each word big-endian, XORed with the next sample; the same again gives the plain bytes back.
void xor_cipher() {
    u8 buffer[16];
    std::memcpy(buffer, plain, 16);
    SubtractiveRng cipher(seed), stream(seed);
    cipher.xor_buffer(buffer, 16);
    for (int i = 0; i < 16; i += 4)
        CHECK(sl_load_be32(buffer + i) == (sl_load_be32(plain + i) ^ stream.next()));
    SubtractiveRng again(seed);
    again.xor_buffer(buffer, 16);
    CHECK(std::memcmp(buffer, plain, 16) == 0);
}

// Each word big-endian, taken from the next sample; the same again gives the plain bytes back.
void subtract_cipher() {
    u8 buffer[16];
    std::memcpy(buffer, plain, 16);
    SubtractiveRng cipher(seed), stream(seed);
    cipher.apply_rng_cipher(buffer, 16);
    for (int i = 0; i < 16; i += 4)
        CHECK(sl_load_be32(buffer + i) == stream.next() - sl_load_be32(plain + i));
    SubtractiveRng again(seed);
    again.apply_rng_cipher(buffer, 16);
    CHECK(std::memcmp(buffer, plain, 16) == 0);
}

} // namespace

int preburst_check_byte_order() {
    swaps();
    gvm_header();
    xor_cipher();
    subtract_cipher();
    if (failures != 0)
        std::printf("preburst_byte_order: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
