// CRI's ADX middleware, with the port's overrides, against the console: ADX streams and ACX tables are big-endian, and
// the game reads them in place as the importer copies them from the disc, so each of their 16- and 32-bit fields must
// read as the console's big-endian CPU read it (docs/architecture.md, list 3). Headers, footers, ACX tables and
// frames are written here byte by byte. The decoders' samples are checked against the console's arithmetic, written
// out here without the game's code; a stream goes through the game's own input, SJ buffers and decoder, as the player
// runs it. With the player's disc (osp_adx_disc), TITLE.adx, bass.acx and SMPL_MEM.ACX are read from its image
// through sonarlib's formats/disc and decoded whole.
#include "types.h"
#include "pso/audio/AdxDecode4.h"
#include "pso/audio/AdxExpand.h"
#include "pso/audio/AdxHeader.h"
#include "pso/audio/AdxbDecoder.h"
#include "pso/audio/AdxtInternal.h"
#include "pso/audio/AudioStreamInput.h"
#include "pso/audio/SjMemoryBuffer.h"
#include "pso/audio/SjRingBuffer.h"

#include <sonar/fmt/disc/disc.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char *what, int line) {
    if (!ok) {
        ++failures;
        std::printf("game_adx.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

// Big-endian stores and loads by shifts, apart from sonar/endian.h, which the overrides use.
void set16(std::vector<u8> &v, size_t at, u32 x) {
    v[at] = (u8)(x >> 8);
    v[at + 1] = (u8)x;
}
void set32(std::vector<u8> &v, size_t at, u32 x) {
    set16(v, at, x >> 16);
    set16(v, at + 2, x);
}
void put16(std::vector<u8> &v, u32 x) {
    v.push_back((u8)(x >> 8));
    v.push_back((u8)x);
}
u32 get16(const u8 *p) {
    return (u32)p[0] << 8 | p[1];
}
u32 get32(const u8 *p) {
    return get16(p) << 16 | get16(p + 2);
}

bool within_one(int got, int want) {
    return got >= want - 1 && got <= want + 1;
}

// Bytes that look random, the same on every run.
struct Bytes {
    u32 x;
    u8 next() {
        x = x * 1103515245u + 12345u;
        return (u8)(x >> 24);
    }
};

// Every SJ buffer the test makes reports its errors here; the game's own handler halts.
int sj_errors = 0;

// The samples that streams through the game's input gave, each checked against the reference, over all channels.
size_t checked_samples = 0;
void count_sj_error(void *, s32) {
    ++sj_errors;
}

// 0x40 bytes of an ADX header, zero but for its fields: the magic number, the header offset, encoding 3 with 18-byte
// blocks of 4-bit samples, mono, 32000 Hz, 1000 samples, the cutoff at 0x10 and the version at 0x12.
std::vector<u8> header_fields(u32 magic, u32 hoff, u32 cutoff, int version) {
    std::vector<u8> h(0x40, 0);
    set16(h, 0, magic);
    set16(h, 2, hoff);
    h[4] = 3;
    h[5] = 18;
    h[6] = 4;
    h[7] = 1;
    set32(h, 8, 32000);
    set32(h, 12, 1000);
    set16(h, 0x10, cutoff);
    h[0x12] = (u8)version;
    return h;
}

// An ADX stream's header as CRI's encoder writes one: hoff + 4 bytes, ending in "(c)CRI", with a cutoff of 500 Hz.
// The stream's frames follow it.
std::vector<u8> stream_header(u32 hoff, int channels, u32 rate, u32 samples, int version) {
    std::vector<u8> h = header_fields(0x8000, hoff, 500, version);
    h.resize(hoff + 4, 0);
    h[7] = (u8)channels;
    set32(h, 8, rate);
    set32(h, 12, samples);
    std::memcpy(&h[hoff - 2], "(c)CRI", 6);
    return h;
}

// The loop block: at 0x14 in a header of a version other than 4, at 0x20 in one of version 4.
void loop_block(std::vector<u8> &h, size_t at, u32 flag, u32 type, u32 count, u32 start_sample, u32 start_byte,
                u32 end_sample, u32 end_byte) {
    set16(h, at, flag);
    set16(h, at + 2, type);
    set16(h, at + 4, 0);
    set16(h, at + 6, count);
    set32(h, at + 8, start_sample);
    set32(h, at + 12, start_byte);
    set32(h, at + 16, end_sample);
    set32(h, at + 20, end_byte);
}

// A version 4 header's four loop points at 0x18, which the decoder takes as its starting delays.
void loop_points(std::vector<u8> &h, const u32 points[4]) {
    for (int i = 0; i < 4; ++i)
        set16(h, 0x18 + 2 * i, points[i]);
}

// A frame: its scale, big-endian, then 16 bytes of two 4-bit samples each, the high one first.
void frame(std::vector<u8> &s, u32 scale, Bytes &bytes) {
    put16(s, scale);
    for (int i = 0; i < 16; ++i)
        s.push_back(bytes.next());
}
void filled_frame(std::vector<u8> &s, u32 scale, u8 byte) {
    put16(s, scale);
    s.insert(s.end(), 16, byte);
}
// A frame of a scale as an encoder writes one, below 0x2000; half of them below 0x100.
void any_frame(std::vector<u8> &s, Bytes &bytes) {
    const u32 high = bytes.next();
    const u32 low = bytes.next();
    const u32 mask = (bytes.next() & 1) != 0 ? 0xFF : 0x1FFF;
    frame(s, (high << 8 | low) & mask, bytes);
}
// The footer: 0x8001 and its length less 4, 18 bytes in all, as SMPL_MEM.ACX's streams end.
void footer(std::vector<u8> &s) {
    put16(s, 0x8001);
    put16(s, 0x000E);
    s.insert(s.end(), 14, 0);
}

// The predictor's coefficients for a high-pass cutoff at a rate, in double precision and rounded toward zero; the
// game computes them in single precision, so its may differ by 1. The build's sonar/legacy/libm.h names MSL's math,
// the game's own, by sqrt and cos, so the host's are called by their builtins.
void coefficients(int cutoff, int rate, int *k0, int *k1) {
    const double pi = 3.14159265358979323846;
    const double a = __builtin_sqrt(2.0) - __builtin_cos(2.0 * pi * cutoff / rate);
    const double b = __builtin_sqrt(2.0) - 1.0;
    const double x = (a - __builtin_sqrt((a + b) * (a - b))) / b;
    *k0 = (int)(x * 8192.0);
    *k1 = (int)(-x * x * 4096.0);
}

// One channel of the console's arithmetic: the 4-bit two's-complement sample times the frame's scale, plus the
// prediction from the last two samples in 4.12 fixed point, rounded down, clipped to 16 bits.
struct History {
    int64_t h1 = 0;
    int64_t h2 = 0;
    int next(int nibble, int scale, int k0, int k1) {
        const int64_t p = (int64_t)k0 * h1 + (int64_t)k1 * h2;
        const int64_t prediction = p >= 0 ? p / 4096 : -((-p + 4095) / 4096);
        int64_t v = (int64_t)nibble * scale + prediction;
        if (v > 32767)
            v = 32767;
        if (v < -32768)
            v = -32768;
        h2 = h1;
        h1 = v;
        return (int)v;
    }
};
int nibble(int n) {
    return n >= 8 ? n - 16 : n;
}
bool frame_ends(const u8 *f) {
    return (f[0] & 0x80) != 0;
}
int frame_scale(const u8 *f) {
    return (int)(get16(f) & 0x1FFF) + 1;
}
// A stereo downmix's sample: 7/10 of the two channels' sum, rounded toward zero, clipped to 16 bits.
int mix(int l, int r) {
    const int64_t t = (int64_t)(l + r) * 7;
    int64_t v = t >= 0 ? t / 10 : -((-t) / 10);
    if (v > 32767)
        v = 32767;
    if (v < -32768)
        v = -32768;
    return (int)v;
}

// What the console's decoder gives for the frames from data on: groups of `channels` frames, a channel's each in turn,
// until a group with a frame whose scale has its top bit set or the end of size bytes. start is the delays as the
// decoder keeps them: the left channel's last two samples, then the right's. With downmix, both outputs get the mix
// of each pair of samples, and each channel's own samples stay its history.
struct Reference {
    std::vector<s16> out[2];
    int groups = 0;
};
Reference reference(const u8 *data, size_t size, int channels, int k0, int k1, const int start[4], bool downmix) {
    Reference r;
    History h[2];
    h[0].h1 = start[0];
    h[0].h2 = start[1];
    h[1].h1 = start[2];
    h[1].h2 = start[3];
    size_t at = 0;
    while (at + 18 * (size_t)channels <= size) {
        const u8 *f = data + at;
        bool ends = false;
        for (int c = 0; c < channels; ++c)
            ends = ends || frame_ends(f + 18 * c);
        if (ends)
            break;
        for (int j = 0; j < 16; ++j) {
            int v[2][2] = {};
            for (int c = 0; c < channels; ++c) {
                const u8 *g = f + 18 * c;
                v[c][0] = h[c].next(nibble(g[2 + j] >> 4), frame_scale(g), k0, k1);
                v[c][1] = h[c].next(nibble(g[2 + j] & 0xF), frame_scale(g), k0, k1);
            }
            for (int k = 0; k < 2; ++k) {
                if (downmix) {
                    const int m = mix(v[0][k], v[1][k]);
                    r.out[0].push_back((s16)m);
                    r.out[1].push_back((s16)m);
                } else {
                    for (int c = 0; c < channels; ++c)
                        r.out[c].push_back((s16)v[c][k]);
                }
            }
        }
        at += 18 * (size_t)channels;
        ++r.groups;
    }
    return r;
}

// The first n samples of got against the reference's, naming the first that differs.
bool same(const s16 *got, const std::vector<s16> &want, size_t n, const char *what) {
    if (want.size() < n) {
        std::printf("game_adx.cpp: %s: the reference has %zu samples, not %zu\n", what, want.size(), n);
        return false;
    }
    for (size_t i = 0; i < n; ++i) {
        if (got[i] != want[i]) {
            std::printf("game_adx.cpp: %s: sample %zu is %d, not %d\n", what, i, got[i], want[i]);
            return false;
        }
    }
    return true;
}

bool all(const s16 *p, size_t n, s16 v) {
    for (size_t i = 0; i < n; ++i)
        if (p[i] != v)
            return false;
    return true;
}

// adx_parse_header_cutoff: the cutoff at 0x10, after the size, the magic number and the header offset.
void parse_cutoff() {
    std::vector<u8> h = header_fields(0x8000, 0x2C, 0x01F4, 3);
    u16 c = 0xAAAA;
    CHECK(adx_parse_header_cutoff(h.data(), 0x12, &c) == 0 && c == 0x01F4);
    c = 0xAAAA;
    CHECK(adx_parse_header_cutoff(h.data(), 0x11, &c) == -1 && c == 0xAAAA);
    // The magic number with its bytes swapped, as a little-endian read of 0x8000 would want them.
    h = header_fields(0x0080, 0x2C, 0x01F4, 3);
    CHECK(adx_parse_header_cutoff(h.data(), 0x40, &c) == -2 && c == 0xAAAA);
    h = header_fields(0x8000, 0x0D, 0x01F4, 3);
    CHECK(adx_parse_header_cutoff(h.data(), 0x40, &c) == -1 && c == 0xAAAA);
    h = header_fields(0x8000, 0x0E, 0x01F4, 3);
    CHECK(adx_parse_header_cutoff(h.data(), 0x40, &c) == 0 && c == 0x01F4);
    // The header offset is signed: 0x8010 is below 0xE.
    c = 0xAAAA;
    h = header_fields(0x8000, 0x8010, 0x01F4, 3);
    CHECK(adx_parse_header_cutoff(h.data(), 0x40, &c) == -1 && c == 0xAAAA);
    // 0x0D00, which a little-endian read takes for 0x000D.
    h = header_fields(0x8000, 0x0D00, 0xFEDC, 3);
    CHECK(adx_parse_header_cutoff(h.data(), 0x40, &c) == 0 && c == 0xFEDC);
}

// adx_parse_header_loop_points: version 4 and later headers' four points at 0x18, zeros before version 4. An error of
// the size, the magic number or the header offset before the version is read is -1, whichever it is.
void parse_loop_points() {
    const u32 points[4] = {0x1234, 0xFEDC, 0x0042, 0x8001};
    u16 a[2];
    u16 b[2];
    auto reset = [&]() { a[0] = a[1] = b[0] = b[1] = 0xAAAA; };
    auto untouched = [&]() { return a[0] == 0xAAAA && a[1] == 0xAAAA && b[0] == 0xAAAA && b[1] == 0xAAAA; };
    auto header = [&](u32 magic, u32 hoff, int version) {
        std::vector<u8> h = header_fields(magic, hoff, 500, version);
        loop_points(h, points);
        return h;
    };
    std::vector<u8> h;
    // The first pair goes to out0[0] and out1[0], the second to out0[1] and out1[1].
    for (int version : {4, 5, 0xFF}) {
        reset();
        h = header(0x8000, 0x3C, version);
        CHECK(adx_parse_header_loop_points(h.data(), 0x40, a, b) == 0);
        CHECK(a[0] == 0x1234 && b[0] == 0xFEDC && a[1] == 0x0042 && b[1] == 0x8001);
    }
    for (int version : {0, 2, 3}) {
        reset();
        h = header(0x8000, 0x3C, version);
        CHECK(adx_parse_header_loop_points(h.data(), 0x40, a, b) == 0);
        CHECK(a[0] == 0 && b[0] == 0 && a[1] == 0 && b[1] == 0);
    }
    reset();
    h = header(0x8000, 0x3C, 4);
    CHECK(adx_parse_header_loop_points(h.data(), 0x13, a, b) == -1 && untouched());
    CHECK(adx_parse_header_loop_points(h.data(), 0x1F, a, b) == -1 && untouched());
    CHECK(adx_parse_header_loop_points(h.data(), 0x20, a, b) == 0 && a[0] == 0x1234 && b[1] == 0x8001);
    reset();
    h = header(0x0080, 0x3C, 4);
    CHECK(adx_parse_header_loop_points(h.data(), 0x40, a, b) == -1 && untouched());
    for (int version : {3, 4}) {
        h = header(0x8000, 0x0F, version);
        CHECK(adx_parse_header_loop_points(h.data(), 0x40, a, b) == -1 && untouched());
    }
    h = header(0x8000, 0x10, 3);
    CHECK(adx_parse_header_loop_points(h.data(), 0x40, a, b) == 0 && a[0] == 0 && b[1] == 0);
    reset();
    h = header(0x8000, 0x1B, 4);
    CHECK(adx_parse_header_loop_points(h.data(), 0x40, a, b) == -1 && untouched());
    h = header(0x8000, 0x1C, 4);
    CHECK(adx_parse_header_loop_points(h.data(), 0x40, a, b) == 0 && a[0] == 0x1234 && a[1] == 0x0042);
    // 0x1C00, which a little-endian read takes for 0x001C.
    reset();
    h = header(0x8000, 0x1C00, 4);
    CHECK(adx_parse_header_loop_points(h.data(), 0x40, a, b) == 0 && b[0] == 0xFEDC);
}

struct Loop {
    s32 enabled = 0x55555555;
    s16 type = 0x5555;
    s16 count = 0x5555;
    s32 start_sample = 0x55555555;
    s32 start_byte = 0x55555555;
    s32 end_sample = 0x55555555;
    s32 end_byte = 0x55555555;
};
s32 parse_loop(std::vector<u8> &h, s32 size, Loop &l) {
    return adx_parse_header_loop(h.data(), size, &l.enabled, &l.type, &l.count, &l.start_sample, &l.start_byte,
                                 &l.end_sample, &l.end_byte);
}
// What an error left: the type zeroed, as the parser zeroes it first, and nothing else written.
bool only_type_zeroed(const Loop &l) {
    return l.type == 0 && l.enabled == 0x55555555 && l.count == 0x5555 && l.start_sample == 0x55555555 &&
           l.start_byte == 0x55555555 && l.end_sample == 0x55555555 && l.end_byte == 0x55555555;
}

// adx_parse_header_loop: the loop block at 0x14, or at 0x20 in a version 4 header, which must reach its end, 0x30 or
// 0x3C; only loop type 1 is read in full.
void parse_loop_block() {
    std::vector<u8> h;
    Loop l;
    // Version 3 reads its block at 0x14; a decoy at 0x20 has type 2.
    h = header_fields(0x8000, 0x2C, 500, 3);
    loop_block(h, 0x20, 0, 2, 0, 0, 0, 0, 0);
    loop_block(h, 0x14, 1, 1, 3, 0x01020304, 0x05060708, 0x090A0B0C, 0x0D0E0F10);
    CHECK(parse_loop(h, 0x30, l) == 0);
    CHECK(l.enabled == 1 && l.type == 1 && l.count == 3 && l.start_sample == 0x01020304 && l.start_byte == 0x05060708 &&
          l.end_sample == 0x090A0B0C && l.end_byte == 0x0D0E0F10);
    // Version 4 reads its block at 0x20; a decoy at 0x14 has type 2.
    l = Loop();
    h = header_fields(0x8000, 0x38, 500, 4);
    loop_block(h, 0x14, 0, 2, 0, 0, 0, 0, 0);
    loop_block(h, 0x20, 1, 1, 0x0102, 0x7F000001, 0x00800000, 0x40302010, 0x00000100);
    CHECK(parse_loop(h, 0x3C, l) == 0);
    CHECK(l.enabled == 1 && l.type == 1 && l.count == 0x0102 && l.start_sample == 0x7F000001 &&
          l.start_byte == 0x00800000 && l.end_sample == 0x40302010 && l.end_byte == 0x00000100);
    // A version above 4 reads at 0x14, as version 3 does.
    l = Loop();
    h = header_fields(0x8000, 0x2C, 500, 5);
    loop_block(h, 0x20, 0, 2, 0, 0, 0, 0, 0);
    loop_block(h, 0x14, 0, 1, 1, 10, 20, 30, 40);
    CHECK(parse_loop(h, 0x30, l) == 0);
    CHECK(l.enabled == 0 && l.type == 1 && l.count == 1 && l.start_sample == 10 && l.end_byte == 40);
    // The flag is signed 16 bits, widened.
    l = Loop();
    h = header_fields(0x8000, 0x2C, 500, 3);
    loop_block(h, 0x14, 0xFFFF, 1, 0xFFFE, 0xFFFFFFFF, 0x80000000, 0, 0);
    CHECK(parse_loop(h, 0x30, l) == 0);
    CHECK(l.enabled == -1 && l.count == -2 && l.start_sample == -1 && l.start_byte == (s32)0x80000000);

    // The first checks, before the version is read.
    l = Loop();
    h = header_fields(0x8000, 0x2C, 500, 3);
    loop_block(h, 0x14, 1, 1, 3, 1, 2, 3, 4);
    CHECK(parse_loop(h, 0x13, l) == -1 && only_type_zeroed(l));
    l = Loop();
    std::vector<u8> swapped = h;
    swapped[0] = 0x00;
    swapped[1] = 0x80;
    CHECK(parse_loop(swapped, 0x30, l) == -2 && only_type_zeroed(l));
    l = Loop();
    set16(h, 2, 0x0F);
    CHECK(parse_loop(h, 0x30, l) == -1 && only_type_zeroed(l));
    // The block's end: 0x30 before and after version 4, 0x3C in version 4; the header offset at least 4 less.
    l = Loop();
    set16(h, 2, 0x2C);
    CHECK(parse_loop(h, 0x2F, l) == -1 && only_type_zeroed(l));
    set16(h, 2, 0x2B);
    CHECK(parse_loop(h, 0x30, l) == -1 && only_type_zeroed(l));
    set16(h, 2, 0x2C);
    CHECK(parse_loop(h, 0x30, l) == 0 && l.count == 3);
    l = Loop();
    h = header_fields(0x8000, 0x38, 500, 4);
    loop_block(h, 0x20, 1, 1, 3, 1, 2, 3, 4);
    CHECK(parse_loop(h, 0x3B, l) == -1 && only_type_zeroed(l));
    set16(h, 2, 0x37);
    CHECK(parse_loop(h, 0x3C, l) == -1 && only_type_zeroed(l));
    set16(h, 2, 0x38);
    CHECK(parse_loop(h, 0x3C, l) == 0 && l.end_byte == 4);
    // A version 4 header whose offset reaches 0x2C but not 0x38 fails, though version 3's would pass.
    l = Loop();
    set16(h, 2, 0x2C);
    CHECK(parse_loop(h, 0x3C, l) == -1 && only_type_zeroed(l));

    // A type other than 1 is -2, after the flag and the type are written; the count and the rest are not.
    for (u32 type : {0u, 2u, 0x0100u}) {
        l = Loop();
        h = header_fields(0x8000, 0x2C, 500, 3);
        loop_block(h, 0x14, 1, type, 3, 1, 2, 3, 4);
        CHECK(parse_loop(h, 0x30, l) == -2);
        CHECK(l.enabled == 1 && l.type == (s16)type && l.count == 0x5555 && l.start_sample == 0x55555555 &&
              l.end_byte == 0x55555555);
    }
}

// adx_parse_packet_header_len: a footer's type, 0x8001, and its length, the 16-bit number after it plus 4.
void parse_packet() {
    u8 p[0x10] = {0x80, 0x01, 0x05, 0x64};
    s16 len = 0x5555;
    CHECK(adx_parse_packet_header_len(p, 0x10, &len) == 0 && len == 0x568);
    p[2] = 0x00;
    p[3] = 0x0E;
    CHECK(adx_parse_packet_header_len(p, 0x10, &len) == 0 && len == 0x12);
    // The length is signed: 0xFFFC + 4 is 0.
    p[2] = 0xFF;
    p[3] = 0xFC;
    CHECK(adx_parse_packet_header_len(p, 0x10, &len) == 0 && len == 0);
    len = 0x5555;
    CHECK(adx_parse_packet_header_len(p, 0x0F, &len) == -1 && len == 0x5555);
    p[1] = 0x00;
    CHECK(adx_parse_packet_header_len(p, 0x10, &len) == -2 && len == 0x5555);
    // The type's bytes swapped, as a little-endian read of 0x8001 would want them.
    p[0] = 0x01;
    p[1] = 0x80;
    CHECK(adx_parse_packet_header_len(p, 0x10, &len) == -2 && len == 0x5555);
}

// adx_find_end_marker: the first 16-bit 0x8000 at an even byte that ends within count bytes.
s32 end_marker(const std::vector<u8> &bytes, s32 count, s16 *out) {
    return adx_find_end_marker((s16 *)const_cast<u8 *>(bytes.data()), count, out);
}
std::vector<u8> marked(std::initializer_list<int> at, u8 first = 0x80, u8 second = 0x00) {
    std::vector<u8> b(32, 0);
    for (int i : at) {
        b[(size_t)i] = first;
        b[(size_t)i + 1] = second;
    }
    return b;
}
void find_end_marker() {
    s16 out = 0x5555;
    CHECK(end_marker(marked({0}), 16, &out) == 0 && out == 0);
    out = 0x5555;
    CHECK(end_marker(marked({14}), 15, &out) == -1 && out == 0);
    CHECK(end_marker(marked({14}), 16, &out) == 0 && out == 14);
    CHECK(end_marker(marked({14}), 17, &out) == 0 && out == 14);
    // 0x8000 with its bytes swapped, as a little-endian read would want them, and 0x8001, are not the marker.
    out = 0x5555;
    CHECK(end_marker(marked({0}, 0x00, 0x80), 16, &out) == -1 && out == 0);
    CHECK(end_marker(marked({0}, 0x80, 0x01), 16, &out) == -1 && out == 0);
    // Only even bytes are read.
    CHECK(end_marker(marked({3}), 16, &out) == -1 && out == 0);
    // Counts too small for any, and below zero.
    for (s32 count : {0, 1, -1, -0x7FFFFFFF}) {
        out = 0x5555;
        CHECK(end_marker(marked({0}), count, &out) == -1 && out == 0);
    }
    CHECK(end_marker(marked({0}), 2, &out) == 0 && out == 0);
    CHECK(end_marker(marked({4, 10}), 32, &out) == 0 && out == 4);
    // A marker at the count, or ending one past it, is not found.
    CHECK(end_marker(marked({8}), 8, &out) == -1 && out == 0);
    CHECK(end_marker(marked({8}), 9, &out) == -1 && out == 0);
    CHECK(end_marker(marked({8}), 10, &out) == 0 && out == 8);
}

// The predictor's coefficients against the formula's, for the rates the disc's streams use.
void predictor_coefficients() {
    struct Case {
        int cutoff, rate, k0, k1;
    };
    const Case cases[] = {{500, 32000, 7034, -3020}, {500, 22050, 6569, -2634}, {500, 44100, 7334, -3283}};
    for (const Case &c : cases) {
        int k0 = 0;
        int k1 = 0;
        coefficients(c.cutoff, c.rate, &k0, &k1);
        CHECK(k0 == c.k0 && k1 == c.k1);
        s16 g0 = 0;
        s16 g1 = 0;
        calc_adx_predictor_coeffs(c.cutoff, c.rate, &g0, &g1);
        CHECK(within_one(g0, c.k0) && within_one(g1, c.k1));
    }
}

// adxb_decode_header: ADX's header by its big-endian magic number, its fields into the decoder, the coefficients for
// its cutoff and rate, and a version 4 header's loop points as the starting delays.
void decode_header() {
    static s16 out[2][0x2060];
    AdxbDecoder *d = AdxbDecoder::alloc_record(2, (u8 *)out, 0x2000, 0x2060);
    CHECK(d != nullptr);
    if (d == nullptr)
        return;
    const u32 points[4] = {0x1234, 0xFEDC, 0x0042, 0x7FFF};
    std::vector<u8> h = stream_header(0x3C, 2, 44100, 0x00012345, 4);
    loop_points(h, points);
    loop_block(h, 0x20, 1, 1, 2, 0x00010203, 0x00040506, 0x00070809, 0x000A0B0C);
    // The magic number's bytes swapped are no header of any format, and the ADX decoder is not reached.
    std::vector<u8> swapped = h;
    swapped[0] = 0x00;
    swapped[1] = 0x80;
    CHECK(adxb_decode_header(d, swapped.data(), (s32)swapped.size()) == 0);
    CHECK(d->header_decode_started == 0);

    CHECK(adxb_decode_header(d, h.data(), (s32)h.size()) == 0x40);
    CHECK(d->header_decode_started == 1 && d->format == 0);
    CHECK(d->encoding_type == 3 && d->block_bytes == 18 && d->bits == 4 && d->channels == 2);
    CHECK(d->rate == 44100 && d->samples == 0x12345 && d->block_samples == 32 && d->cutoff == 500);
    CHECK(d->loop_enabled == 1 && d->loop_type == 1 && d->loop_count == 2 && d->loop_start_sample == 0x00010203 &&
          d->loop_start_byte == 0x00040506 && d->loop_end_sample == 0x00070809 && d->loop_end_byte == 0x000A0B0C);
    // The left channel's delays are the first two points, the right's first the third; the fourth is not read, as
    // adx_decoder_channel_set_delay writes the third delay twice and the fourth never.
    const AdxDecoderChannel *c = d->channel;
    CHECK(c->delay_samples[0] == 0x1234 && c->delay_samples[1] == (s16)0xFEDC && c->delay_samples[2] == 0x0042 &&
          c->delay_samples[3] == 0);
    CHECK(within_one(c->coef_k0, 7334) && within_one(c->coef_k1, -3283));

    // Version 3: no loop points, so the delays go back to zero.
    h = stream_header(0x2C, 1, 32000, 1000, 3);
    loop_block(h, 0x14, 0, 1, 1, 0, 0x30, 1000, 0x30 + 32 * 18);
    CHECK(adxb_decode_header(d, h.data(), (s32)h.size()) == 0x30);
    CHECK(d->channels == 1 && d->rate == 32000 && d->samples == 1000 && d->loop_enabled == 0 &&
          d->loop_end_byte == 0x30 + 32 * 18);
    CHECK(c->delay_samples[0] == 0 && c->delay_samples[1] == 0 && c->delay_samples[2] == 0 && c->delay_samples[3] == 0);
    CHECK(within_one(c->coef_k0, 7034) && within_one(c->coef_k1, -3020));
    d->clear_record();
}

// The coefficients for a cutoff of 500 Hz at 32000 Hz.
const s16 K0 = 7034;
const s16 K1 = -3020;
const s16 SENTINEL = 0x5A5A;

// decode_adx_mono_blocks: each frame's 32 samples, the delays kept between calls, a scale with its top bit set ending
// the stream.
void mono_decoder() {
    Bytes bytes{0x1234};
    std::vector<u8> s;
    // A scale of 0x124, and first bytes whose samples are 7, -1, -8 and 0.
    put16(s, 0x0123);
    s.push_back(0x7F);
    s.push_back(0x80);
    for (int i = 0; i < 14; ++i)
        s.push_back(bytes.next());
    frame(s, 0x0080, bytes);
    // Bits 13 and 14 are not the scale's: this one is 2.
    frame(s, 0x6001, bytes);
    // The largest scale, with samples of 7 and then -8, clips at both ends.
    filled_frame(s, 0x1FFF, 0x77);
    filled_frame(s, 0x1FFF, 0x88);
    frame(s, 0x0000, bytes);
    const size_t end = s.size();
    footer(s);

    const int start[4] = {100, -50, 0, 0};
    const Reference want = reference(s.data(), s.size(), 1, K0, K1, start, false);
    CHECK(want.groups == 6);

    std::vector<s16> out(8 * 32, SENTINEL);
    s16 dly[2] = {100, -50};
    CHECK(decode_adx_mono_blocks((s8 *)s.data(), 6, out.data(), dly, K0, K1) == 6);
    CHECK(same(out.data(), want.out[0], 192, "mono"));
    // The first four by hand: 7 * 0x124 + (7034 * 100 - 3020 * -50) / 4096 rounded down, and so on.
    CHECK(out[0] == 2252 && out[1] == 3501 && out[2] == 2015 && out[3] == 879);
    CHECK(all(&out[96], 32, 32767) && all(&out[128], 32, -32768));
    CHECK(all(&out[192], 64, SENTINEL));
    CHECK(dly[0] == out[191] && dly[1] == out[190]);

    // Asked for seven, it meets the footer as the seventh and returns the six before it, the delays not written.
    std::fill(out.begin(), out.end(), SENTINEL);
    dly[0] = 100;
    dly[1] = -50;
    CHECK(decode_adx_mono_blocks((s8 *)s.data(), 7, out.data(), dly, K0, K1) == 6);
    CHECK(same(out.data(), want.out[0], 192, "mono to the footer"));
    CHECK(all(&out[192], 64, SENTINEL) && dly[0] == 100 && dly[1] == -50);

    // The footer first: nothing.
    std::fill(out.begin(), out.end(), SENTINEL);
    CHECK(decode_adx_mono_blocks((s8 *)s.data() + end, 3, out.data(), dly, K0, K1) == 0);
    CHECK(all(out.data(), out.size(), SENTINEL) && dly[0] == 100 && dly[1] == -50);
    // No frames: nothing, the delays written back as they were.
    CHECK(decode_adx_mono_blocks((s8 *)s.data(), 0, out.data(), dly, K0, K1) == 0);
    CHECK(all(out.data(), out.size(), SENTINEL) && dly[0] == 100 && dly[1] == -50);
}

struct Stereo {
    std::vector<s16> l = std::vector<s16>(4 * 32, SENTINEL);
    std::vector<s16> r = std::vector<s16>(4 * 32, SENTINEL);
    s16 dl[2] = {100, -50};
    s16 dr[2] = {-300, 200};
};

// decode_adx_stereo and decode_adx_stereo_downmix, and adx_decode_stereo_blocks choosing between them: frames in
// pairs, left then right; the count is of frames, so an odd count's last is not decoded.
void stereo_decoder() {
    Bytes bytes{0xBEEF};
    std::vector<u8> s;
    frame(s, 0x0123, bytes);
    frame(s, 0x0456, bytes);
    frame(s, 0x6001, bytes);
    frame(s, 0x0001, bytes);
    frame(s, 0x1FFF, bytes);
    frame(s, 0x0800, bytes);
    footer(s);
    footer(s);
    const int start[4] = {100, -50, -300, 200};
    const Reference want = reference(s.data(), s.size(), 2, K0, K1, start, false);
    CHECK(want.groups == 3);

    Stereo o;
    CHECK(decode_adx_stereo((s8 *)s.data(), 6, o.l.data(), o.dl, o.r.data(), o.dr, K0, K1) == 6);
    CHECK(same(o.l.data(), want.out[0], 96, "stereo left") && same(o.r.data(), want.out[1], 96, "stereo right"));
    CHECK(all(&o.l[96], 32, SENTINEL) && all(&o.r[96], 32, SENTINEL));
    CHECK(o.dl[0] == o.l[95] && o.dl[1] == o.l[94] && o.dr[0] == o.r[95] && o.dr[1] == o.r[94]);
    o = Stereo();
    CHECK(decode_adx_stereo((s8 *)s.data(), 7, o.l.data(), o.dl, o.r.data(), o.dr, K0, K1) == 7);
    CHECK(same(o.l.data(), want.out[0], 96, "stereo of 7") && same(o.r.data(), want.out[1], 96, "stereo of 7"));
    CHECK(all(&o.l[96], 32, SENTINEL) && all(&o.r[96], 32, SENTINEL));

    // The footer as the second pair's right frame: the first pair, the delays not written.
    std::vector<u8> t(s.begin(), s.begin() + 3 * 18);
    footer(t);
    o = Stereo();
    CHECK(decode_adx_stereo((s8 *)t.data(), 6, o.l.data(), o.dl, o.r.data(), o.dr, K0, K1) == 2);
    CHECK(same(o.l.data(), want.out[0], 32, "stereo to R") && same(o.r.data(), want.out[1], 32, "stereo to R"));
    CHECK(all(&o.l[32], 96, SENTINEL) && all(&o.r[32], 96, SENTINEL));
    CHECK(o.dl[0] == 100 && o.dl[1] == -50 && o.dr[0] == -300 && o.dr[1] == 200);
    // The footer first, as the left frame of the first pair: nothing.
    std::vector<u8> u;
    footer(u);
    frame(u, 0x0123, bytes);
    o = Stereo();
    CHECK(decode_adx_stereo((s8 *)u.data(), 2, o.l.data(), o.dl, o.r.data(), o.dr, K0, K1) == 0);
    CHECK(all(o.l.data(), o.l.size(), SENTINEL) && all(o.r.data(), o.r.size(), SENTINEL));
    CHECK(o.dl[0] == 100 && o.dr[1] == 200);
    o = Stereo();
    CHECK(decode_adx_stereo_downmix((s8 *)t.data(), 6, o.l.data(), o.dl, o.r.data(), o.dr, K0, K1) == 2);
    CHECK(o.dl[0] == 100 && o.dl[1] == -50 && o.dr[0] == -300 && o.dr[1] == 200);
    o = Stereo();
    CHECK(decode_adx_stereo_downmix((s8 *)u.data(), 2, o.l.data(), o.dl, o.r.data(), o.dr, K0, K1) == 0);
    CHECK(all(o.l.data(), o.l.size(), SENTINEL) && all(o.r.data(), o.r.size(), SENTINEL));

    // Through adx_decode_stereo_blocks: separate channels by default, then mixed down.
    o = Stereo();
    CHECK(adx_decode_stereo_blocks((s8 *)s.data(), 6, o.l.data(), o.dl, o.r.data(), o.dr, K0, K1) == 6);
    CHECK(same(o.l.data(), want.out[0], 96, "stereo blocks") && same(o.r.data(), want.out[1], 96, "stereo blocks"));
    adx_set_stereo_downmix(1);
    const Reference mixed = reference(s.data(), s.size(), 2, K0, K1, start, true);
    o = Stereo();
    CHECK(adx_decode_stereo_blocks((s8 *)s.data(), 6, o.l.data(), o.dl, o.r.data(), o.dr, K0, K1) == 6);
    CHECK(same(o.l.data(), mixed.out[0], 96, "downmix left") && same(o.r.data(), mixed.out[1], 96, "downmix right"));
    CHECK(all(&o.l[96], 32, SENTINEL) && all(&o.r[96], 32, SENTINEL));
    // Each channel's history is its own samples, not the mix.
    CHECK(o.dl[0] == want.out[0][95] && o.dl[1] == want.out[0][94] && o.dr[0] == want.out[1][95] &&
          o.dr[1] == want.out[1][94]);
    // 32767 and -32768 mix to 0, rounded toward zero from -0.7; 32767 twice clips.
    std::vector<u8> m;
    filled_frame(m, 0x1FFF, 0x77);
    filled_frame(m, 0x1FFF, 0x88);
    filled_frame(m, 0x1FFF, 0x77);
    filled_frame(m, 0x1FFF, 0x77);
    o = Stereo();
    o.dl[0] = o.dl[1] = o.dr[0] = o.dr[1] = 0;
    CHECK(adx_decode_stereo_blocks((s8 *)m.data(), 2, o.l.data(), o.dl, o.r.data(), o.dr, K0, K1) == 2);
    CHECK(all(o.l.data(), 32, 0) && all(o.r.data(), 32, 0));
    CHECK(o.dl[0] == 32767 && o.dl[1] == 32767 && o.dr[0] == -32768 && o.dr[1] == -32768);
    CHECK(adx_decode_stereo_blocks((s8 *)m.data() + 36, 2, &o.l[32], o.dl, &o.r[32], o.dr, K0, K1) == 2);
    CHECK(all(&o.l[32], 32, 32767) && all(&o.r[32], 32, 32767));
    adx_set_stereo_downmix(0);
}

// What the game's stream input hands on as a stream decodes, by channel.
struct Output {
    std::vector<s16> samples[2];
    int bad_calls = 0;
};
void collect(void *context, s32 channel, u8 *data, s32 bytes) {
    Output *out = static_cast<Output *>(context);
    if (channel < 0 || channel > 1 || bytes < 0 || (bytes & 1) != 0 || (bytes > 0 && data == nullptr)) {
        ++out->bad_calls;
        return;
    }
    const s16 *p = reinterpret_cast<const s16 *>(data);
    out->samples[channel].insert(out->samples[channel].end(), p, p + bytes / 2);
}

// Two output rings as adx_create_stream_player makes them: 0x4000 bytes and 0xC0 more past their end, the second
// 0x2060 samples after the first, where the decoder writes the right channel.
s16 ring_memory[2][0x2060];
void make_rings(SjRingBuffer *rings[2]) {
    for (int i = 0; i < 2; ++i) {
        rings[i] = sj_ring_buffer_create(ring_memory[i], 0x4000, 0xC0);
        if (rings[i] != nullptr)
            sj_ring_buffer_set_error_callback(rings[i], count_sj_error, nullptr);
    }
}
void destroy_rings(SjRingBuffer *rings[2]) {
    for (int i = 0; i < 2; ++i)
        sj_ring_buffer_destroy(rings[i]);
}
// Takes everything the decoder put in the rings, as the player's sound output would.
void drain(SjRingBuffer *rings[2]) {
    for (int i = 0; i < 2; ++i) {
        for (;;) {
            SjChunk c;
            sj_ring_buffer_get_chunk(rings[i], 1, 0x7FFFFFFF, &c);
            if (c.size <= 0)
                break;
            sj_ring_buffer_put_chunk(rings[i], 0, &c);
        }
    }
}
// Runs the stream input until its stream ends (state 3) or cap steps; returns the steps.
int run(AudioStreamInputState *st, SjRingBuffer *rings[2], int cap) {
    int steps = 0;
    while (steps < cap && audio_stream_get_state(st) != 3) {
        process_audio_stream_input(st);
        drain(rings);
        ++steps;
    }
    return steps;
}

// One stream through a stream input of its own: its first size bytes in an SJ memory buffer, decoded into two rings.
struct Result {
    Output out;
    s32 state = -1;
    s32 readable = -1;
    s16 k0 = 0;
    s16 k1 = 0;
    int steps = 0;
};
Result stream(std::vector<u8> &bytes, size_t size, int channels, int cap) {
    Result r;
    SjRingBuffer *rings[2];
    make_rings(rings);
    SjMemoryBuffer *mem = sj_memory_buffer_create(bytes.data(), (s32)size);
    CHECK(rings[0] != nullptr && rings[1] != nullptr && mem != nullptr);
    if (rings[0] == nullptr || rings[1] == nullptr || mem == nullptr)
        return r;
    sj_memory_buffer_set_error_callback(mem, count_sj_error, nullptr);
    AudioStreamInputState *st = alloc_audio_stream_state((SjRingBuffer *)mem, channels, rings);
    CHECK(st != nullptr);
    if (st == nullptr)
        return r;
    st->output_callback = collect;
    st->output_context = &r.out;
    audio_stream_start(st);
    r.steps = run(st, rings, cap);
    r.state = audio_stream_get_state(st);
    r.readable = mem->readable_bytes;
    r.k0 = st->decoder->channel->coef_k0;
    r.k1 = st->decoder->channel->coef_k1;
    st->reset_entry();
    sj_memory_buffer_destroy(mem);
    destroy_rings(rings);
    return r;
}

// What a stream gave against the reference for the ADX stream at s, which holds size bytes: the samples its header
// counts, or as many as its frames hold if fewer, for each of its channels, and none for a channel it lacks.
void check_output(const Output &out, const u8 *s, size_t size, s16 k0, s16 k1, const int start[4], const char *what) {
    const int channels = s[7];
    const size_t data = get16(s + 2) + 4;
    const size_t samples = get32(s + 12);
    const Reference want = reference(s + data, size - data, channels, k0, k1, start, false);
    const size_t n = samples < want.out[0].size() ? samples : want.out[0].size();
    CHECK(out.bad_calls == 0);
    for (int c = 0; c < 2; ++c) {
        const size_t expected = c < channels ? n : 0;
        if (out.samples[c].size() != expected) {
            std::printf("game_adx.cpp: %s: channel %d gave %zu samples, not %zu\n", what, c, out.samples[c].size(),
                        expected);
            ++failures;
        } else if (expected > 0 && !same(out.samples[c].data(), want.out[c], n, what)) {
            ++failures;
        } else {
            checked_samples += expected;
        }
    }
}

// Streams through the game's input: the header parsed from the memory buffer, the frames decoded into the rings, and
// the stream ended by its footer, read big-endian at the start of what is left, or by its sample count.
void stream_input() {
    Bytes bytes{7};
    const int zero[4] = {0, 0, 0, 0};

    // Stereo, version 4, its footer after three pairs though its header counts 200 samples. The delays start at
    // the loop points as adxb_decode_header set them: the left's the first two, the right's the third and 0.
    const u32 points[4] = {0x0123, 0xFF00, 0x0456, 0x7777};
    std::vector<u8> s = stream_header(0x3C, 2, 44100, 200, 4);
    loop_points(s, points);
    loop_block(s, 0x20, 0, 1, 0, 0, 0, 0, 0);
    for (int i = 0; i < 6; ++i)
        any_frame(s, bytes);
    size_t at = s.size();
    footer(s);
    Result r = stream(s, s.size(), 2, 1000);
    CHECK(r.state == 3 && r.readable == (s32)(s.size() - at));
    CHECK(within_one(r.k0, 7334) && within_one(r.k1, -3283));
    const int delays[4] = {0x0123, (s16)0xFF00, 0x0456, 0};
    check_output(r.out, s.data(), s.size(), r.k0, r.k1, delays, "stereo stream");
    CHECK(r.out.samples[0].size() == 96);

    // Mono, its header counting 70 samples of 300 frames: the first step decodes 256 frames, as many as the ring
    // holds, and the stream ends by its count with the rest unread.
    s = stream_header(0x20, 1, 22050, 70, 3);
    for (int i = 0; i < 300; ++i)
        any_frame(s, bytes);
    r = stream(s, s.size(), 1, 1000);
    CHECK(r.state == 3 && r.readable == (s32)(s.size() - (0x24 + 256 * 18)));
    CHECK(within_one(r.k0, 6569) && within_one(r.k1, -2634));
    check_output(r.out, s.data(), s.size(), r.k0, r.k1, zero, "mono stream");
    CHECK(r.out.samples[0].size() == 70);

    // Mono, two frames and the footer's first two bytes, at the memory buffer's end: 64 of the 100 samples.
    s = stream_header(0x2C, 1, 32000, 100, 3);
    loop_block(s, 0x14, 1, 1, 1, 0, 0x30, 100, 0x30 + 4 * 18);
    any_frame(s, bytes);
    any_frame(s, bytes);
    s.push_back(0x80);
    s.push_back(0x01);
    r = stream(s, s.size(), 1, 1000);
    CHECK(r.state == 3 && r.readable == 2);
    CHECK(within_one(r.k0, 7034) && within_one(r.k1, -3020));
    check_output(r.out, s.data(), s.size(), r.k0, r.k1, zero, "cut stream");
    CHECK(r.out.samples[0].size() == 64);
    // One byte short of the footer, the stream never ends: each step decodes nothing, as on the console.
    s.pop_back();
    r = stream(s, s.size(), 1, 50);
    CHECK(r.state == 2 && r.steps == 50 && r.readable == 1);
    check_output(r.out, s.data(), s.size(), r.k0, r.k1, zero, "stream one byte short");
}

// A stream player as adx_create_stream_player makes one, with what ADXT_StartMemIdx and the stream input use: two
// output rings and a stream input on them, its other fields zero.
struct Player {
    AdxtPlayer p;
    SjRingBuffer *rings[2] = {nullptr, nullptr};
    Output out;
    bool open() {
        std::memset(&p, 0, sizeof p);
        make_rings(rings);
        if (rings[0] == nullptr || rings[1] == nullptr)
            return false;
        p.max_channels = 2;
        p.output_rings[0] = rings[0];
        p.output_rings[1] = rings[1];
        p.input_state = alloc_audio_stream_state(nullptr, 2, rings);
        if (p.input_state == nullptr)
            return false;
        p.input_state->output_callback = collect;
        p.input_state->output_context = &out;
        // Values no start gives, so a check sees what a start set.
        p.source_type = 7;
        p.sync_mode_flag = 3;
        return true;
    }
    void close() {
        stop_audio_stream(&p);
        p.input_state->reset_entry();
        destroy_rings(rings);
    }
    s16 k0() const {
        return p.input_state->decoder->channel->coef_k0;
    }
    s16 k1() const {
        return p.input_state->decoder->channel->coef_k1;
    }
};

// Starts stream index of the ACX at table with ADXT_StartMemIdx, as the game does, checks what the start set, and runs
// the stream until it ends or cap steps. Returns false when the start rejected the index, after checking that it
// left the player stopped and its source type and sync flag as they were.
bool play(Player &pl, u8 *table, s32 index, int cap) {
    const int before = failures;
    pl.out = Output();
    const u8 type = pl.p.source_type;
    pl.p.stat = 5;
    pl.p.sync_mode_flag = 3;
    ADXT_StartMemIdx(&pl.p, table, index);
    SjMemoryBuffer *mem = (SjMemoryBuffer *)pl.p.input_sj;
    const s32 count = (s32)get32(table + 4);
    bool started = false;
    if (index < 0 || index >= count) {
        CHECK(mem == nullptr && pl.p.stat == 0 && pl.p.source_type == type && pl.p.sync_mode_flag == 3);
        CHECK(audio_stream_get_state(pl.p.input_state) == 0);
    } else {
        CHECK(mem != nullptr);
        if (mem != nullptr) {
            sj_memory_buffer_set_error_callback(mem, count_sj_error, nullptr);
            CHECK(pl.p.source_type == 2 && pl.p.stat == 1 && pl.p.sync_mode_flag == 0);
            CHECK(mem->in_use == 1 && mem->buffer == table + get32(table + 8 * ((size_t)index + 1)));
            CHECK(mem->buffer_size == 0x40000000 && mem->readable_bytes == 0x40000000 && mem->read_position == 0);
            CHECK(pl.p.input_state->source == pl.p.input_sj && audio_stream_get_state(pl.p.input_state) == 1);
            run(pl.p.input_state, pl.rings, cap);
            CHECK(audio_stream_get_state(pl.p.input_state) == 3);
            started = true;
        }
    }
    if (failures != before)
        std::printf("  (stream %d of the ACX)\n", (int)index);
    return started;
}

// What a played stream left in its memory buffer: all but the stream's header and its frames up to the footer.
bool read_to_footer(const Player &pl, const u8 *s, size_t size) {
    const int zero[4] = {0, 0, 0, 0};
    const size_t data = get16(s + 2) + 4;
    const Reference want = reference(s + data, size - data, s[7], 0, 0, zero, false);
    const SjMemoryBuffer *mem = (const SjMemoryBuffer *)pl.p.input_sj;
    return mem != nullptr && mem->readable_bytes == (s32)(0x40000000 - (data + (size_t)want.groups * 18 * s[7]));
}

// ADXT_StartMemIdx on an ACX table written here: the count and each stream's offset read big-endian, an index out of
// range rejected, each stream played from its offset to its footer.
void start_mem_idx() {
    Bytes bytes{99};
    const int zero[4] = {0, 0, 0, 0};
    std::vector<u8> e0 = stream_header(0x2C, 1, 32000, 150, 3);
    for (int i = 0; i < 5; ++i)
        any_frame(e0, bytes);
    footer(e0);
    std::vector<u8> e1 = stream_header(0x20, 2, 32000, 64, 3);
    for (int i = 0; i < 4; ++i)
        any_frame(e1, bytes);
    footer(e1);
    std::vector<u8> acx(0x18, 0);
    const u32 off0 = 0x18;
    const u32 off1 = off0 + (u32)e0.size();
    set32(acx, 0, 0);
    set32(acx, 4, 2);
    set32(acx, 8, off0);
    set32(acx, 12, (u32)e0.size());
    set32(acx, 16, off1);
    set32(acx, 20, (u32)e1.size());
    acx.insert(acx.end(), e0.begin(), e0.end());
    acx.insert(acx.end(), e1.begin(), e1.end());
    acx.resize(acx.size() + 0x2000, 0);

    Player pl;
    CHECK(pl.open());
    if (pl.p.input_state == nullptr)
        return;
    CHECK(!play(pl, acx.data(), 2, 1000));
    CHECK(!play(pl, acx.data(), -1, 1000));
    CHECK(!play(pl, acx.data(), 0x7FFFFFFF, 1000));
    if (play(pl, acx.data(), 1, 1000)) {
        CHECK(within_one(pl.k0(), 7034) && within_one(pl.k1(), -3020));
        check_output(pl.out, acx.data() + off1, e1.size(), pl.k0(), pl.k1(), zero, "ACX stream 1");
        CHECK(pl.out.samples[0].size() == 64 && read_to_footer(pl, acx.data() + off1, e1.size()));
    }
    // The next start stops the stream and destroys its memory buffer.
    if (play(pl, acx.data(), 0, 1000)) {
        check_output(pl.out, acx.data() + off0, e0.size(), pl.k0(), pl.k1(), zero, "ACX stream 0");
        CHECK(pl.out.samples[0].size() == 150 && read_to_footer(pl, acx.data() + off0, e0.size()));
    }
    SjMemoryBuffer *mem = (SjMemoryBuffer *)pl.p.input_sj;
    stop_audio_stream(&pl.p);
    CHECK(mem != nullptr && mem->in_use == 0 && pl.p.input_sj == nullptr && pl.p.stat == 0);
    pl.close();
}

// The player's disc image, read through a host file.
struct HostFile {
    std::FILE *file = nullptr;
};
int read_host(void *user, uint64_t offset, void *buffer, size_t size) {
    std::FILE *f = static_cast<HostFile *>(user)->file;
    return fseeko(f, (off_t)offset, SEEK_SET) == 0 && std::fread(buffer, 1, size, f) == size;
}
const char *format_name(sl_disc_format format) {
    static const char *const names[] = {"unknown", "GCM", "Wii", "RVZ", "WIA", "GCZ", "CISO", "WBFS", "TGC"};
    return (unsigned)format < sizeof names / sizeof names[0] ? names[format] : "unknown";
}

// The first regular file in dir that sonarlib's formats/disc reads as a GameCube image of GPOE8P, open; NULL with
// the reason in why when there is none. source and host must outlive the disc.
sl_disc *open_disc(const char *dir, HostFile &host, sl_disc_source &source, std::string &why) {
    namespace fs = std::filesystem;
    std::error_code ec;
    why = std::string("no GameCube image of GPOE8P in ") + dir;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e;
        if (!it->is_regular_file(e))
            continue;
        const uintmax_t size = it->file_size(e);
        if (e || size < 0x440)
            continue;
        const std::string path = it->path().string();
        host.file = std::fopen(path.c_str(), "rb");
        if (host.file == nullptr)
            continue;
        source.read = read_host;
        source.user = &host;
        source.size = size;
        sl_disc_format format = SL_DISC_FORMAT_UNKNOWN;
        sl_disc *disc = nullptr;
        if (sl_disc_identify(&source, &format) == SL_DISC_OK && format != SL_DISC_FORMAT_GCM) {
            why += "; " + path + " is a " + format_name(format) + " image, which formats/disc does not read";
        } else if (format == SL_DISC_FORMAT_GCM && sl_disc_open(&source, &disc) == SL_DISC_OK) {
            if (std::strcmp(sl_disc_get_info(disc)->id, "GPOE8P") == 0)
                return disc;
            sl_disc_close(disc);
        }
        std::fclose(host.file);
        host.file = nullptr;
    }
    return nullptr;
}

// A file of the disc, followed by 0x2000 zero bytes, as no stream's reads reach.
bool read_disc_file(const sl_disc *disc, const char *name, std::vector<u8> &data, size_t &size) {
    uint32_t index = 0;
    sl_disc_entry entry;
    const bool found = sl_disc_find(disc, name, &index) == SL_DISC_OK &&
                       sl_disc_entry_get(disc, index, &entry) == SL_DISC_OK && entry.is_directory == 0;
    if (!found) {
        std::printf("game_adx.cpp: the disc has no file %s\n", name);
        ++failures;
        return false;
    }
    size = (size_t)entry.size;
    data.assign(size + 0x2000, 0);
    size_t got = 0;
    if (sl_disc_read_file(disc, index, 0, data.data(), size, &got) != SL_DISC_OK || got != size) {
        std::printf("game_adx.cpp: %s could not be read from the disc\n", name);
        ++failures;
        return false;
    }
    return true;
}

// The frames of the ADX stream at s from its data on, until a frame whose scale has its top bit set: their count, and
// whether any scale has bit 13 or 14 set, as no encoder writes and as a scale read in the wrong byte order would.
size_t count_frames(const u8 *s, size_t size, bool &garbage, size_t &end) {
    garbage = false;
    size_t at = get16(s + 2) + 4;
    size_t frames = 0;
    while (at + 2 <= size && !frame_ends(s + at)) {
        garbage = garbage || get16(s + at) >= 0x2000;
        at += 18;
        ++frames;
    }
    end = at;
    return frames;
}

// TITLE.adx: the title's music, one stereo stream with a loop, its fields read as the disc holds them, then decoded
// start to end through the game's input.
void title_adx(const sl_disc *disc) {
    std::vector<u8> f;
    size_t size = 0;
    if (!read_disc_file(disc, "TITLE.adx", f, size))
        return;
    CHECK(size == 4943872);
    if (size != 4943872)
        return;
    u8 *h = f.data();
    CHECK(get16(h) == 0x8000 && get16(h + 2) == 0x77C && h[4] == 3 && h[5] == 18 && h[6] == 4 && h[7] == 2);
    CHECK(get32(h + 8) == 32000 && get32(h + 12) == 4391591 && get16(h + 0x10) == 500 && h[0x12] == 3);
    u16 cutoff = 0;
    CHECK(adx_parse_header_cutoff(h, 0x1000, &cutoff) == 0 && cutoff == 500);
    u16 a[2] = {1, 1};
    u16 b[2] = {1, 1};
    CHECK(adx_parse_header_loop_points(h, 0x1000, a, b) == 0 && a[0] == 0 && a[1] == 0 && b[0] == 0 && b[1] == 0);
    Loop l;
    std::vector<u8> header(h, h + 0x780);
    CHECK(parse_loop(header, 0x780, l) == 0);
    CHECK(l.enabled == 0 && l.type == 1 && l.count == 1 && l.start_sample == 0x1FE400 && l.start_byte == 0x23E800 &&
          l.end_sample == 0x430280 && l.end_byte == 0x4B6A50);
    CHECK(l.start_sample == (s32)get32(h + 0x1C) && l.start_byte == (s32)get32(h + 0x20) &&
          l.end_sample == (s32)get32(h + 0x24) && l.end_byte == (s32)get32(h + 0x28));

    bool garbage = true;
    size_t end = 0;
    const size_t frames = count_frames(h, size, garbage, end);
    CHECK(!garbage && frames == 274476 && end == 0x4B6A98);
    CHECK(frames == 2 * ((4391591 + 31) / 32));
    s16 len = 0;
    CHECK(adx_parse_packet_header_len(h + end, (s32)(size - end), &len) == 0 && end + (size_t)len == size);

    const int zero[4] = {0, 0, 0, 0};
    Result r = stream(f, size, 2, 1 << 20);
    CHECK(r.state == 3 && r.readable == (s32)(size - end));
    CHECK(within_one(r.k0, 7034) && within_one(r.k1, -3020));
    check_output(r.out, h, size, r.k0, r.k1, zero, "TITLE.adx");
    CHECK(r.out.samples[0].size() == 4391591);
}

struct AcxEntry {
    u32 offset, length, samples;
};

// Each stream of an ACX from the disc, played with ADXT_StartMemIdx and checked against the reference; the index past
// the last rejected.
void play_acx(u8 *t, const AcxEntry *entries, u32 count, int channels, int k0, int k1, const char *name) {
    const int zero[4] = {0, 0, 0, 0};
    CHECK(get32(t) == 0 && get32(t + 4) == count);
    Player pl;
    CHECK(pl.open());
    if (pl.p.input_state == nullptr)
        return;
    for (u32 i = 0; i < count; ++i) {
        const AcxEntry &e = entries[i];
        CHECK(get32(t + 8 * (i + 1)) == e.offset && get32(t + 8 * (i + 1) + 4) == e.length);
        u8 *s = t + e.offset;
        CHECK(get16(s) == 0x8000 && s[7] == channels && get32(s + 12) == e.samples);
        bool garbage = true;
        size_t end = 0;
        const size_t frames = count_frames(s, e.length, garbage, end);
        CHECK(!garbage && frames == (size_t)channels * ((e.samples + 31) / 32));
        s16 len = 0;
        CHECK(adx_parse_packet_header_len(s + end, (s32)(e.length - end), &len) == 0 && end + (size_t)len == e.length);
        if (!play(pl, t, (s32)i, 100000))
            continue;
        CHECK(within_one(pl.k0(), k0) && within_one(pl.k1(), k1));
        const int before = failures;
        check_output(pl.out, s, e.length, pl.k0(), pl.k1(), zero, name);
        CHECK(pl.out.samples[0].size() == e.samples && read_to_footer(pl, s, e.length));
        if (failures != before)
            std::printf("  (%s stream %u)\n", name, (unsigned)i);
    }
    CHECK(!play(pl, t, (s32)count, 1000));
    pl.close();
}

// bass.acx: one stereo stream at 32000 Hz.
void bass_acx(const sl_disc *disc) {
    std::vector<u8> f;
    size_t size = 0;
    if (!read_disc_file(disc, "bass.acx", f, size))
        return;
    CHECK(size == 77840);
    const AcxEntry entries[] = {{0x10, 0x13000, 67770}};
    play_acx(f.data(), entries, 1, 2, 7034, -3020, "bass.acx");
}

// SMPL_MEM.ACX: ten mono streams at 22050 Hz, each but the last followed by the next's header, which
// adx_find_end_marker finds from the stream's end.
void smpl_mem_acx(const sl_disc *disc) {
    std::vector<u8> f;
    size_t size = 0;
    if (!read_disc_file(disc, "SMPL_MEM.ACX", f, size))
        return;
    CHECK(size == 102840);
    const AcxEntry entries[] = {{0x58, 0x2F52, 21417},    {0x2FAC, 0xDBF0, 100000}, {0x10B9C, 0x17C4, 10705},
                                {0x12360, 0x18F6, 11261}, {0x13C58, 0xA20, 4507},   {0x14678, 0xE58, 6403},
                                {0x154D0, 0xF78, 6930},   {0x16448, 0xD4A, 5922},   {0x17194, 0xD26, 5874},
                                {0x17EBC, 0x12FC, 8528}};
    CHECK(entries[9].offset + entries[9].length == size);
    play_acx(f.data(), entries, 10, 1, 6569, -2634, "SMPL_MEM.ACX");
    for (int i = 0; i < 9; ++i) {
        const u32 end = entries[i].offset + entries[i].length;
        std::vector<u8> after(f.begin() + end, f.begin() + end + 0x10);
        s16 at = -1;
        CHECK(end_marker(after, 0x10, &at) == 0 && (u32)at == entries[i + 1].offset - end);
    }
}

} // namespace

int osp_check_adx() {
    parse_cutoff();
    parse_loop_points();
    parse_loop_block();
    parse_packet();
    find_end_marker();
    predictor_coefficients();
    decode_header();
    mono_decoder();
    stereo_decoder();
    stream_input();
    start_mem_idx();
    CHECK(sj_errors == 0);
    std::printf("osp_adx: %zu samples of streams checked\n", checked_samples);
    if (failures != 0)
        std::printf("osp_adx: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}

int osp_check_adx_disc(const char *dir) {
    HostFile host;
    sl_disc_source source;
    std::string why;
    sl_disc *disc = open_disc(dir, host, source, why);
    if (disc == nullptr) {
        std::printf("osp_adx_disc: %s: skipped\n", why.c_str());
        return 77;
    }
    title_adx(disc);
    bass_acx(disc);
    smpl_mem_acx(disc);
    sl_disc_close(disc);
    std::fclose(host.file);
    CHECK(sj_errors == 0);
    std::printf("osp_adx_disc: %zu samples of the disc's streams checked\n", checked_samples);
    if (failures != 0)
        std::printf("osp_adx_disc: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
