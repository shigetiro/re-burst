// The game's PRS decoder, PrsDecoder::prs_decompress (system/prs.cpp) through the window the port gives it for each
// thread (override/PrsDecoder_prs_decompress.cpp), against sonarlib's formats/prs, which the importer decodes and
// encodes with. Streams written here bit by bit decode to the bytes they spell in both, a copy from before the output
// fails in both, sonarlib's encoder writes streams the game reads back, and two threads decode at once, each through
// its own window. With the player's disc (preburst_prs_disc), each of its 53 PRS files, ChatSensor.prs deciphered by
// the game's own SubtractiveRng first, decodes to the same bytes in both and encodes again to a stream the game reads.
#include "types.h"
#include "pso/system/SubtractiveRng.h"
#include "pso/system/prs.h"

#include "disc_image.hpp"

#include <sonar/endian.h>
#include <sonar/fmt/prs/prs.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("game_prs.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

using Bytes = std::vector<u8>;

// The bytes past a decode's end that neither decoder may write.
constexpr size_t guard = 64;
constexpr u8 guard_byte = 0xA5;

// A PRS stream, written as the decoder reads it: each control byte is put where the decoder reads it, before the
// data bytes of the command whose bits it holds, and its bits are read from the lowest.
struct Writer {
    Bytes out;
    size_t control = 0;
    int bits = 8;

    void bit(u32 b) {
        if (bits == 8) {
            control = out.size();
            out.push_back(0);
            bits = 0;
        }
        out[control] |= (u8)((b & 1) << bits);
        ++bits;
    }
    void literal(u8 b) {
        bit(1);
        out.push_back(b);
    }
    // 2 to 5 bytes from 1 to 256 bytes back.
    void short_copy(u32 size, u32 distance) {
        bit(0);
        bit(0);
        bit((size - 2) >> 1);
        bit(size - 2);
        out.push_back((u8)(0x100 - distance));
    }
    // 1 to 256 bytes from 1 to 8191 bytes back; 3 to 9 of them in the word alone.
    void long_copy(u32 size, u32 distance, bool in_word) {
        const u32 word = (0x2000 - distance) << 3 | (in_word ? size - 2 : 0);
        bit(0);
        bit(1);
        out.push_back((u8)word);
        out.push_back((u8)(word >> 8));
        if (!in_word)
            out.push_back((u8)(size - 1));
    }
    Bytes end() {
        bit(0);
        bit(1);
        out.push_back(0);
        out.push_back(0);
        return out;
    }
};

// The game's decode of a stream into an output of size bytes and a guard: the size it returns, or -1.
s32 game_decode(const Bytes& stream, size_t size, Bytes& out) {
    out.assign(size + guard, guard_byte);
    Bytes in = stream;
    return (s32)prs_decompress_buffer(in.data(), out.data());
}

bool guard_intact(const Bytes& out, size_t size) {
    for (size_t i = size; i < out.size(); ++i)
        if (out[i] != guard_byte)
            return false;
    return true;
}

// Both decoders on a stream that spells want.
void decodes_to(const Bytes& stream, const Bytes& want, const char* what) {
    size_t decoded = 0, used = 0;
    const bool sized = sl_prs_decoded_size(stream.data(), stream.size(), &decoded, &used) == SL_PRS_OK;
    if (!sized || decoded != want.size() || used != stream.size()) {
        std::printf("game_prs.cpp: %s: formats/prs sizes it as %zu bytes from %zu, not %zu from %zu\n", what, decoded,
                    used, want.size(), stream.size());
        ++failures;
        return;
    }
    Bytes ours(want.size() + guard, guard_byte);
    size_t ours_size = 0;
    const bool ours_ok =
        sl_prs_decode(stream.data(), stream.size(), ours.data(), want.size(), &ours_size) == SL_PRS_OK &&
        ours_size == want.size() && (want.empty() || std::memcmp(ours.data(), want.data(), want.size()) == 0);
    Bytes game;
    const s32 game_size = game_decode(stream, want.size(), game);
    const bool game_ok = game_size == (s32)want.size() &&
                         (want.empty() || std::memcmp(game.data(), want.data(), want.size()) == 0) &&
                         guard_intact(game, want.size());
    if (!ours_ok || !game_ok) {
        std::printf("game_prs.cpp: %s: formats/prs %s, the game's decoder %s (%d bytes)\n", what,
                    ours_ok ? "agrees" : "differs", game_ok ? "agrees" : "differs", (int)game_size);
        ++failures;
    }
}

// sonarlib's stream of data, which the game's decoder reads back.
void round_trip(const Bytes& data, const char* what) {
    Bytes stream(sl_prs_encode_bound(data.size()));
    size_t size = 0;
    if (sl_prs_encode(data.data(), data.size(), stream.data(), stream.size(), &size) != SL_PRS_OK) {
        std::printf("game_prs.cpp: %s: formats/prs does not encode it\n", what);
        ++failures;
        return;
    }
    stream.resize(size);
    decodes_to(stream, data, what);
}

// Bytes of a fixed pattern: a generator's, so a run is the same each time.
Bytes noise(size_t size, u32 seed) {
    Bytes v(size);
    for (size_t i = 0; i < size; ++i) {
        seed = seed * 1103515245u + 12345u;
        v[i] = (u8)(seed >> 16);
    }
    return v;
}

void by_hand() {
    decodes_to(Writer{}.end(), {}, "the end marker alone");
    {
        Writer w;
        for (u8 c : {'P', 'S', 'O'})
            w.literal(c);
        decodes_to(w.end(), {'P', 'S', 'O'}, "three literals");
    }
    {
        // A short copy that overlaps its own output, and one of each size from 256 bytes back.
        Writer w;
        Bytes want = {'a', 'b'};
        w.literal('a');
        w.literal('b');
        w.short_copy(4, 2);
        want.insert(want.end(), {'a', 'b', 'a', 'b'});
        const Bytes lit = noise(250, 1);
        for (u8 c : lit)
            w.literal(c);
        want.insert(want.end(), lit.begin(), lit.end());
        for (u32 size = 2; size <= 5; ++size) {
            w.short_copy(size, 256);
            for (u32 i = 0; i < size; ++i)
                want.push_back(want[want.size() - 256]);
        }
        decodes_to(w.end(), want, "short copies");
    }
    {
        // Long copies: each size the word holds, the shortest and longest of the counted ones, from the farthest
        // distance the word holds.
        Writer w;
        Bytes want = noise(8191, 2);
        for (u8 c : want)
            w.literal(c);
        for (u32 size = 3; size <= 9; ++size) {
            w.long_copy(size, 8191, true);
            for (u32 i = 0; i < size; ++i)
                want.push_back(want[want.size() - 8191]);
        }
        for (u32 size : {1u, 2u, 255u, 256u}) {
            w.long_copy(size, 8191, false);
            for (u32 i = 0; i < size; ++i)
                want.push_back(want[want.size() - 8191]);
        }
        w.long_copy(256, 1, false);
        for (u32 i = 0; i < 256; ++i)
            want.push_back(want.back());
        decodes_to(w.end(), want, "long copies");
    }
    {
        // Copies that read across the window's flushes, at every 0x17FF bytes of output: from bytes already moved
        // into the output, from the window, and both.
        Writer w;
        Bytes want = noise(0x17F0, 3);
        for (u8 c : want)
            w.literal(c);
        while (want.size() < 0x17FF * 4) {
            const u32 distance = want.size() % 3 == 0 ? 8191u : want.size() % 3 == 1 ? 20u : 0x1800u;
            const u32 from = std::min<u32>(distance, (u32)want.size());
            w.long_copy(256, from, false);
            for (u32 i = 0; i < 256; ++i)
                want.push_back(want[want.size() - from]);
        }
        decodes_to(w.end(), want, "copies across the window's flushes");
    }
    {
        // A copy from before the output's first byte: formats/prs refuses it, and the game's decoder returns -1.
        Writer w;
        w.literal('x');
        w.short_copy(3, 2);
        const Bytes stream = w.end();
        Bytes out(16);
        size_t size = 0;
        CHECK(sl_prs_decode(stream.data(), stream.size(), out.data(), out.size(), &size) == SL_PRS_BAD_COPY);
        Bytes game;
        CHECK(game_decode(stream, 16, game) == -1);
    }
}

void round_trips() {
    round_trip({}, "no bytes");
    round_trip({7}, "one byte");
    round_trip(Bytes(0x9000, 0), "a run of zeros");
    round_trip(noise(0x9000, 4), "noise");
    Bytes text;
    for (int i = 0; i < 2000; ++i) {
        const std::string line = "line " + std::to_string(i % 37) + " of the title's text\n";
        text.insert(text.end(), line.begin(), line.end());
    }
    round_trip(text, "repeating text");
}

// Two threads decode at once, each through its own window: on the console one thread decoded.
void two_threads() {
    const Bytes a = noise(0x17FF * 5 + 3, 5), b = Bytes(0x17FF * 7 + 1, 0x5A);
    Bytes sa(sl_prs_encode_bound(a.size())), sb(sl_prs_encode_bound(b.size()));
    size_t na = 0, nb = 0;
    CHECK(sl_prs_encode(a.data(), a.size(), sa.data(), sa.size(), &na) == SL_PRS_OK);
    CHECK(sl_prs_encode(b.data(), b.size(), sb.data(), sb.size(), &nb) == SL_PRS_OK);
    sa.resize(na);
    sb.resize(nb);
    bool ok_a = true, ok_b = true;
    const auto run = [](const Bytes& stream, const Bytes& want, bool& ok) {
        for (int i = 0; i < 20 && ok; ++i) {
            Bytes out;
            ok = game_decode(stream, want.size(), out) == (s32)want.size() &&
                 std::memcmp(out.data(), want.data(), want.size()) == 0;
        }
    };
    std::thread ta(run, std::cref(sa), std::cref(a), std::ref(ok_a));
    std::thread tb(run, std::cref(sb), std::cref(b), std::ref(ok_b));
    ta.join();
    tb.join();
    CHECK(ok_a && ok_b);
}

// A file of the disc's in the PRS form the game decodes: ChatSensor.prs is deciphered first, as
// load_encrypted_text_archive does (MallocLoadFilePrc.cpp:1204), its header's decompressed size and seed big-endian.
bool prs_stream_of(const char* path, Bytes& file, size_t& plain_size, bool& sized) {
    sized = false;
    if (std::strcmp(path, "ChatSensor.prs") != 0)
        return true;
    if (file.size() < 8)
        return false;
    plain_size = sl_load_be32(file.data());
    const u32 seed = sl_load_be32(file.data() + 4);
    file.erase(file.begin(), file.begin() + 8);
    // The cipher works a word at a time and reads the last word whole, so it gets the stream padded to one.
    const size_t size = file.size();
    file.resize((size + 3) & ~(size_t)3, 0);
    SubtractiveRng rng;
    rng.set_seed((s32)seed);
    rng.xor_buffer(file.data(), (s32)size);
    file.resize(size);
    sized = true;
    return true;
}

} // namespace

int preburst_check_prs() {
    by_hand();
    round_trips();
    two_threads();
    if (failures != 0)
        std::printf("preburst_prs: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}

int preburst_check_prs_disc(const char* dir) {
    preburst_test::DiscImage disc;
    std::string why;
    if (!disc.open(dir, why)) {
        std::printf("preburst_prs_disc: %s: skipped\n", why.c_str());
        return 77;
    }
    size_t files = 0, decoded_bytes = 0;
    for (const std::string& path : disc.files()) {
        if (!preburst_test::path_matches("*.prs", path.c_str()))
            continue;
        ++files;
        Bytes file;
        size_t plain_size = 0;
        bool sized = false;
        if (!disc.read(path.c_str(), file) || !prs_stream_of(path.c_str(), file, plain_size, sized)) {
            std::printf("preburst_prs_disc: %s could not be read\n", path.c_str());
            ++failures;
            continue;
        }
        size_t decoded = 0, used = 0;
        if (sl_prs_decoded_size(file.data(), file.size(), &decoded, &used) != SL_PRS_OK ||
            (sized && decoded != plain_size)) {
            std::printf("preburst_prs_disc: %s is not a PRS stream formats/prs reads\n", path.c_str());
            ++failures;
            continue;
        }
        Bytes ours(decoded);
        size_t ours_size = 0;
        CHECK(sl_prs_decode(file.data(), file.size(), ours.data(), ours.size(), &ours_size) == SL_PRS_OK &&
              ours_size == decoded);
        decodes_to(file, ours, path.c_str());
        round_trip(ours, path.c_str());
        decoded_bytes += decoded;
    }
    CHECK(files == 53);
    std::printf(
        "preburst_prs_disc: %zu PRS files, %zu bytes decoded, read alike by the game's decoder and formats/prs\n",
        files, decoded_bytes);
    if (failures != 0)
        std::printf("preburst_prs_disc: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
