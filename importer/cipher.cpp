// SPDX-License-Identifier: GPL-3.0-or-later
// The cipher of the game's encrypted files, and PRS through sonarlib's formats/prs. The generator is
// SubtractiveRng's (pso/system/SubtractiveRng.cpp), and the cipher its xor_buffer as the port overrides it
// (override/SubtractiveRng_xor_buffer.cpp), so the importer reads and writes the bytes the port's game reads; the
// cipher test (tests/import_test.cpp, preburst_import_cipher) checks both against the game's own unit.
#include "preburst_import.hpp"

#include <sonar/endian.h>
#include <sonar/fmt/prs/prs.h>

#include <cstring>

namespace preburst_import {

// SubtractiveRng::set_seed (SubtractiveRng.cpp:91): the 55 words from the seed, in the order 21 * i % 55, then four
// refills, and the position at the end, so the first sample refills again. The game's words are s32 and wrap; these
// are unsigned, which wrap the same.
Rng::Rng(uint32_t seed) {
    table_[0] = 0;
    table_[55] = seed;
    uint32_t prev = 1;
    for (int i = 1; i < 55; ++i) {
        const int idx = (21 * i) % 55;
        table_[idx] = prev;
        prev = seed - prev;
        seed = table_[idx];
    }
    refill();
    refill();
    refill();
    refill();
    pos_ = 55;
}

// SubtractiveRng::refill (SubtractiveRng.cpp:81).
void Rng::refill() {
    for (int i = 1; i < 25; ++i)
        table_[i] -= table_[i + 31];
    for (int i = 25; i < 56; ++i)
        table_[i] -= table_[i - 24];
}

// SubtractiveRng::next (SubtractiveRng.cpp:71).
uint32_t Rng::next() {
    const int32_t last = pos_;
    pos_ = last + 1;
    if (last + 1 > 55) {
        refill();
        pos_ = 1;
    }
    return table_[pos_];
}

void xor_words(uint8_t* data, size_t size, uint32_t seed) {
    Rng rng(seed);
    for (size_t i = 0; i + 4 <= size; i += 4)
        sl_store_be32(data + i, sl_load_be32(data + i) ^ rng.next());
}

bool prs_decode(const uint8_t* stream, size_t size, Bytes& out, std::string& error) {
    size_t decoded = 0, used = 0;
    sl_prs_result r = sl_prs_decoded_size(stream, size, &decoded, &used);
    if (r != SL_PRS_OK) {
        error = std::string("the PRS stream does not decode: ") + sl_prs_result_string(r);
        return false;
    }
    out.assign(decoded, 0);
    r = sl_prs_decode(stream, size, out.data(), out.size(), &decoded);
    if (r != SL_PRS_OK) {
        error = std::string("the PRS stream does not decode: ") + sl_prs_result_string(r);
        return false;
    }
    out.resize(decoded);
    return true;
}

bool prs_encode(const uint8_t* data, size_t size, Bytes& out, std::string& error) {
    out.assign(sl_prs_encode_bound(size), 0);
    size_t encoded = 0;
    const sl_prs_result r = sl_prs_encode(data, size, out.data(), out.size(), &encoded);
    if (r != SL_PRS_OK) {
        error = std::string("PRS encoding failed: ") + sl_prs_result_string(r);
        return false;
    }
    out.resize(encoded);
    return true;
}

bool decipher(const uint8_t* file, size_t size, Order header, Enciphered& out, std::string& error) {
    if (size < cipher_header_size) {
        error = "shorter than the cipher's header of 8 bytes";
        return false;
    }
    out.plain_size = load32(file, header);
    out.seed = load32(file + 4, header);
    // The game deciphers (size - 8 + 3) / 4 words, the last one past the file's end when the stream is not whole
    // words; the stream's end marker comes before those bytes, so zeros stand in for them.
    Bytes stream(file + cipher_header_size, file + size);
    stream.resize((stream.size() + 3) & ~size_t{3}, 0);
    xor_words(stream.data(), stream.size(), out.seed);
    if (!prs_decode(stream.data(), stream.size(), out.plain, error))
        return false;
    if (out.plain.size() != out.plain_size) {
        error = "decodes to " + std::to_string(out.plain.size()) + " bytes, not the header's " +
                std::to_string(out.plain_size);
        return false;
    }
    return true;
}

bool encipher(const uint8_t* plain, size_t size, uint32_t seed, Bytes& out, std::string& error) {
    if (size > UINT32_MAX) {
        error = "more plain bytes than the header's size holds";
        return false;
    }
    Bytes stream;
    if (!prs_encode(plain, size, stream, error))
        return false;
    stream.resize((stream.size() + 3) & ~size_t{3}, 0);
    xor_words(stream.data(), stream.size(), seed);
    out.assign(cipher_header_size, 0);
    store32(out.data(), static_cast<uint32_t>(size), Order::host);
    store32(out.data() + 4, seed, Order::host);
    out.insert(out.end(), stream.begin(), stream.end());
    return true;
}

} // namespace preburst_import
