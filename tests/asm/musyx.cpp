// The musyx group's fallbacks: the chorus's resamplers do_src1 and do_src2 (musyx/runtime/Chorus/chorus_fx) and the
// reverb's DoCrossTalk and HandleReverb (musyx/runtime/StdReverb/reverb), each on an impulse, a constant and a
// full-scale signal that clamps. The values are worked from the assembly in exact rationals: each single-precision
// instruction rounds its exact result once (fmadds and fnmsubs fused), an int32 becomes a single through the
// 0x43300000 doubleword less i2fMagic (fsubs, so rounded to single), fctiwz truncates and fctiw rounds half to even,
// both clamping to [INT32_MIN, INT32_MAX]. Where a value is not small enough to follow by hand, the literal is that
// working's result, with a checksum over the whole output.
#include "asm_test.h"

#include "musyx/musyx.h"
#include "musyx/SoundReverb.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

// chorus_fx.c's and reverb.c's own, which no header declares.
extern "C" {
void do_src1(void* src);
void do_src2(void* src);
void DoCrossTalk(void* a, void* b, f32 start, f32 end);
void HandleReverb(void* sptr, void* rv, int k);
}

namespace {

using preburst_asm::exact;

constexpr int32_t kMax = INT32_MAX;
constexpr int32_t kMin = INT32_MIN;

void eq(const char* what, int64_t got, int64_t want) { exact(what, got, want); }

void eq_at(const char* what, const char* field, int i, int64_t got, int64_t want) {
    char name[128];
    std::snprintf(name, sizeof name, "%s %s[%d]", what, field, i);
    exact(name, got, want);
}

void eq_field(const char* what, const char* field, int64_t got, int64_t want) {
    char name[128];
    std::snprintf(name, sizeof name, "%s %s", what, field);
    exact(name, got, want);
}

void exact_field(const char* what, const char* field, float got, float want) {
    char name[128];
    std::snprintf(name, sizeof name, "%s %s", what, field);
    exact(name, got, want);
}

int64_t sum(const s32* v, int n) {
    int64_t s = 0;
    for (int i = 0; i < n; ++i)
        s += v[i];
    return s;
}

// The sum of i * v[i], which a reordering of the outputs changes.
int64_t weighted_sum(const s32* v, int n) {
    int64_t s = 0;
    for (int i = 0; i < n; ++i)
        s += static_cast<int64_t>(i) * v[i];
    return s;
}

// do_src1 and do_src2: 160 outputs, each the four input samples f1..f4 (oldest first) times the four taps of a
// rsmpTab12khz entry. posLo + pitchLo's carry steps the input once (do_src1) or once more than the step every output
// takes (do_src2), posHi wrapping from trigger to target. The entry is rlwinm r10, r4, 7, 21, 27 of posLo (803BF5AC,
// 803BF744): posLo rotated left 7, masked to 0x7f0, which takes posLo's top 3 bits and its low 4, not its top 7, so
// posLo 0, 0x40000000, 0x80000000, 0xc0000000 read entries 0, 2, 4, 6. The taps are multiples of 2^-15; as numerators
// of 32768, entry 0 is 3195, 26287, 3329, -32 (sum 32779), entry 2 2936, 26270, 3608, -38 (32776), entry 4 2688,
// 26230, 3897, -46 (32769) and entry 6 2451, 26169, 4199, -54 (32765).

using SrcFn = void (*)(void*);

struct Src {
    s32 dest[160];
    s32 old[3];
    _SND_CHORUS_SRCINFO info;
};

void run_src(SrcFn fn, Src& s, s32* smp, s32 old0, s32 old1, s32 old2, u32 posLo, u32 posHi, u32 pitchLo, u32 trigger,
             u32 target) {
    std::memset(s.dest, 0x5a, sizeof s.dest); // every output is written
    s.old[0] = old0;
    s.old[1] = old1;
    s.old[2] = old2;
    s.info = _SND_CHORUS_SRCINFO{s.dest, smp, s.old, posLo, posHi, pitchLo, 0, trigger, target};
    fn(&s.info);
}

void check_src_state(const char* what, const Src& s, s32 old0, s32 old1, s32 old2, u32 posLo, u32 posHi) {
    eq_at(what, "old", 0, s.old[0], old0);
    eq_at(what, "old", 1, s.old[1], old1);
    eq_at(what, "old", 2, s.old[2], old2);
    eq_field(what, "posLo", s.info.posLo, posLo);
    eq_field(what, "posHi", s.info.posHi, posHi);
}

// A 32768 impulse at smpBase[2], pitchLo 0x80000000 (half a sample an output, entries 0 and 4 in turn).
// do_src1: output 3 carries the impulse into f4, so outputs 4 to 11 are 32768 times one tap each, exact: entry 0's
// f4 tap -32, entry 4's -46, then f3's 3329 and 3897, f2's 26287 and 26230, f1's 3195 and 2688. 160 half steps leave
// posHi at 80.
// do_src2 steps 1.5 samples an output: output 0 steps to smpBase[1], output 1's carry two more, to f3 = the impulse
// and f4 = smpBase[3], so output 2 is entry 0's f3 tap, 3329, output 3 (one step, the impulse in f2) entry 4's f2
// tap, 26230, and output 3's carry steps it out. posHi ends at 240.
void test_src_impulse(SrcFn fn, const char* what, const int (&at)[8], const s32 (&value)[8], int n, u32 posHi) {
    static s32 smp[480];
    std::memset(smp, 0, sizeof smp);
    smp[2] = 32768;
    Src s;
    run_src(fn, s, smp, 0, 0, 0, 0, 0, 0x80000000u, 480, 0);
    s32 want[160] = {};
    for (int i = 0; i < n; ++i)
        want[at[i]] = value[i];
    for (int i = 0; i < 160; ++i)
        eq_at(what, "dest", i, s.dest[i], want[i]);
    check_src_state(what, s, 0, 0, 0, 0, posHi);
}

// A constant c in all 8 samples and old, pitchLo 0x40000000 (a quarter), trigger 8 and target 0 so posHi wraps: the
// outputs cycle through entries 0, 2, 4, 6, c times the taps' sum over 32768. For 1000 that is exact (125 * sum /
// 4096): 1000.34, 1000.24, 1000.03, 999.88, truncated 1000, 1000, 1000, 999. For INT32_MAX (2^31 as a single) and
// INT32_MIN, 2^16 times the sum, exact: entries 0, 2 and 4 pass 2^31 and clamp, 6 gives +-2147287040. old is the last
// three samples, 2^31 clamping to INT32_MAX. do_src1 steps 40 samples and do_src2 200, both multiples of 8, so posHi
// ends at 0, as posLo does after 160 quarters.
void test_src_constant(SrcFn fn, const char* what, s32 c, const s32 (&cycle)[4], s32 old) {
    s32 smp[8];
    for (s32& x : smp)
        x = c;
    Src s;
    run_src(fn, s, smp, c, c, c, 0, 0, 0x40000000u, 8, 0);
    for (int i = 0; i < 160; ++i)
        eq_at(what, "dest", i, s.dest[i], cycle[i % 4]);
    check_src_state(what, s, old, old, old, 0, 0);
}

void test_do_src() {
    const int at1[8] = {4, 5, 6, 7, 8, 9, 10, 11};
    const s32 value1[8] = {-32, -46, 3329, 3897, 26287, 26230, 3195, 2688};
    test_src_impulse(do_src1, "do_src1 impulse", at1, value1, 8, 80);
    const int at2[8] = {2, 3};
    const s32 value2[8] = {3329, 26230};
    test_src_impulse(do_src2, "do_src2 impulse", at2, value2, 2, 240);

    const s32 c1000[4] = {1000, 1000, 1000, 999};
    const s32 cmax[4] = {kMax, kMax, kMax, 2147287040};
    const s32 cmin[4] = {kMin, kMin, kMin, -2147287040};
    test_src_constant(do_src1, "do_src1 constant 1000", 1000, c1000, 1000);
    test_src_constant(do_src2, "do_src2 constant 1000", 1000, c1000, 1000);
    test_src_constant(do_src1, "do_src1 constant INT32_MAX", kMax, cmax, kMax);
    test_src_constant(do_src2, "do_src2 constant INT32_MAX", kMax, cmax, kMax);
    test_src_constant(do_src1, "do_src1 constant INT32_MIN", kMin, cmin, kMin);
    test_src_constant(do_src2, "do_src2 constant INT32_MIN", kMin, cmin, kMin);

    // 12 mixed samples ((i * 7919) % 20001 - 10000), old 123, -456, 789, starting at posLo 0x10000000, posHi 3, trigger
    // 12 and target 1, at odd pitches, so outputs truncate toward zero from both sides and posHi wraps to 1. Output 0
    // is entry 0 on old and smpBase[3]: (123 * 3195 - 456 * 26287 + 789 * 3329 + 6244 * 32) / 32768 = -267.56, exact,
    // truncated to -267 for both. The rest is the working's result.
    s32 mixed[12];
    for (int i = 0; i < 12; ++i)
        mixed[i] = (i * 7919) % 20001 - 10000;
    {
        Src s;
        run_src(do_src1, s, mixed, 123, -456, 789, 0x10000000u, 3, 0x2468ace1u, 12, 1);
        const s32 head[10] = {-267, -229, -175, -107, -20, 66, 154, -2401, -2875, -3332};
        const s32 tail[5] = {3282, 3612, 3854, 3942, 3895};
        for (int i = 0; i < 10; ++i)
            eq_at("do_src1 mixed", "dest", i, s.dest[i], head[i]);
        for (int i = 0; i < 5; ++i)
            eq_at("do_src1 mixed", "dest", 155 + i, s.dest[155 + i], tail[i]);
        eq("do_src1 mixed sum", sum(s.dest, 160), 115387);
        check_src_state("do_src1 mixed", s, -2895, -2081, 5838, 0xd16c0ca0u, 3);
    }
    {
        Src s;
        run_src(do_src2, s, mixed, 123, -456, 789, 0x10000000u, 3, 0x9e3779b9u, 12, 1);
        const s32 head[10] = {-267, -3477, 2892, 943, 1712, 7195, 4067, 3917, -2459, 2497};
        const s32 tail[5] = {3279, -2206, 1815, 983, 4047};
        for (int i = 0; i < 10; ++i)
            eq_at("do_src2 mixed", "dest", i, s.dest[i], head[i]);
        for (int i = 0; i < 5; ++i)
            eq_at("do_src2 mixed", "dest", 155 + i, s.dest[155 + i], tail[i]);
        eq("do_src2 mixed sum", sum(s.dest, 160), 133113);
        check_src_state("do_src2 mixed", s, 9594, -2488, 5431, 0xf2ac13a0u, 8);
    }
}

// DoCrossTalk: each of 160 pairs becomes a' = a * end + b * start and b' = a * (start * 0.6) + b * (end * 0.6), the
// products and the sum each rounded to single, then fctiw, to nearest.
struct Pair {
    s32 a[160], b[160];
};

void check_crosstalk(const char* what, const Pair& p, const s32 (&a)[160], const s32 (&b)[160]) {
    for (int i = 0; i < 160; ++i) {
        eq_at(what, "a", i, p.a[i], a[i]);
        eq_at(what, "b", i, p.b[i], b[i]);
    }
}

void test_crosstalk() {
    // start 0.25 and end 0.75; start * 0.6 is 0x1.333334p-3 (0.15000001) and end * 0.6 0x1.ccccccep-2 (0.45000002).
    // a[0] = 10000 gives a' 7500 and b' 1500.0001, 1500; b[1] = 10000 gives a' 2500 and b' 4500.0002, 4500; a[159] =
    // -10000, in the unrolled tail's pair, -7500 and -1500; b[158] = -7 gives a' -1.75, to nearest -2 (truncated it
    // would be -1), and b' -3.15, -3.
    {
        Pair p = {};
        p.a[0] = 10000;
        p.b[1] = 10000;
        p.a[159] = -10000;
        p.b[158] = -7;
        DoCrossTalk(p.a, p.b, 0.25f, 0.75f);
        s32 a[160] = {}, b[160] = {};
        a[0] = 7500, b[0] = 1500, a[1] = 2500, b[1] = 4500;
        a[158] = -2, b[158] = -3, a[159] = -7500, b[159] = -1500;
        check_crosstalk("DoCrossTalk impulse", p, a, b);
    }
    // 1000 in both: a' 750 + 250 = 1000, b' 150.00001 + 450.00002, 600.
    {
        Pair p;
        for (int i = 0; i < 160; ++i)
            p.a[i] = p.b[i] = 1000;
        DoCrossTalk(p.a, p.b, 0.25f, 0.75f);
        s32 a[160], b[160];
        for (int i = 0; i < 160; ++i)
            a[i] = 1000, b[i] = 600;
        check_crosstalk("DoCrossTalk constant", p, a, b);
    }
    // Halves: a[i] = 2i + 1, b 0, start = end = 0.5, so a' = i + 0.5 rounds to the even neighbor, i for even i and
    // i + 1 for odd; b' = (2i + 1) * 0.3000000119 (0.5 * 0.6, a single), whose first eight round to 0, 1, 2, 2, 3, 3,
    // 4, 4.
    {
        Pair p = {};
        for (int i = 0; i < 160; ++i)
            p.a[i] = 2 * i + 1;
        DoCrossTalk(p.a, p.b, 0.5f, 0.5f);
        const s32 head[8] = {0, 1, 2, 2, 3, 3, 4, 4};
        for (int i = 0; i < 160; ++i)
            eq_at("DoCrossTalk halves", "a", i, p.a[i], i % 2 ? i + 1 : i);
        for (int i = 0; i < 8; ++i)
            eq_at("DoCrossTalk halves", "b", i, p.b[i], head[i]);
        eq("DoCrossTalk halves b sum", sum(p.b, 160), 7683);
    }
    // Full scale, start = end = 1: INT32_MAX is 2^31 as a single, so a' = 2^32 and b' = 2^31 * 1.2 clamp to INT32_MAX,
    // INT32_MIN in both to INT32_MIN, and INT32_MAX against INT32_MIN cancels to 0.
    const struct {
        const char* what;
        s32 a, b, want;
    } full[3] = {
        {"DoCrossTalk INT32_MAX", kMax, kMax, kMax},
        {"DoCrossTalk INT32_MIN", kMin, kMin, kMin},
        {"DoCrossTalk INT32_MAX, INT32_MIN", kMax, kMin, 0},
    };
    for (const auto& f : full) {
        Pair p;
        for (int i = 0; i < 160; ++i)
            p.a[i] = f.a, p.b[i] = f.b;
        DoCrossTalk(p.a, p.b, 1.0f, 1.0f);
        s32 want[160];
        for (s32& x : want)
            x = f.want;
        check_crosstalk(f.what, p, want, want);
    }
}

// HandleReverb on reverb k = 1: per sample x, three combs each store feedback * last + x and read back the slot
// written length - 1 samples before (write offset 0, read offset 4); their sum passes two allpasses (store v =
// coloration * last + in, out -(coloration * v - last)), is scaled by 0.3, low-passed (damping * lowPassLast + in),
// and passes a third allpass; the output is wet * (mix * 0.6) + x * (0.6 - mix * 0.6), truncated. The combs are 3, 5
// and 7 samples long, the allpasses 2, 3 and 4.
struct Reverb {
    SoundReverb rv;
    f32 comb[3][7];
    f32 allPass[3][4];
    f32 preDelay[120];
    s32 samples[160];
};

const int kCombLength[3] = {3, 5, 7};
const int kAllPassLength[3] = {2, 3, 4};

void setup_reverb(Reverb& r, f32 coloration, f32 mix, f32 damping, f32 fb0, f32 fb1, f32 fb2, s32 preDelayFrames) {
    std::memset(&r.rv, 0, sizeof r.rv);
    std::memset(r.comb, 0, sizeof r.comb);
    std::memset(r.allPass, 0, sizeof r.allPass);
    std::memset(r.preDelay, 0, sizeof r.preDelay);
    for (int j = 0; j < 3; ++j) {
        SoundReverbDelay& c = r.rv.comb[3 + j];
        c.readOffset = 4;
        c.byteLength = 4 * kCombLength[j];
        c.samples = r.comb[j];
        SoundReverbDelay& a = r.rv.allPass[3 + j];
        a.readOffset = 4;
        a.byteLength = 4 * kAllPassLength[j];
        a.samples = r.allPass[j];
    }
    r.rv.coloration = coloration;
    r.rv.mix = mix;
    r.rv.damping = damping;
    r.rv.feedback[3] = fb0;
    r.rv.feedback[4] = fb1;
    r.rv.feedback[5] = fb2;
    r.rv.preDelayFrames = preDelayFrames;
    r.rv.preDelay[1] = r.preDelay;
    r.rv.preDelayCurrent[1] = r.preDelay;
    r.rv.lowPassLast[0] = 5.0f; // the other reverbs' state stays
    r.rv.lowPassLast[2] = 7.0f;
}

struct ReverbWant {
    s32 head[16];
    int64_t sum, weighted;
    s32 tail[4];
    f32 lowPassLast;
    s32 combWrite[3], combRead[3];
    f32 combLast[3];
    s32 allPassWrite[3], allPassRead[3];
    f32 allPassLast[3];
};

void check_reverb(const char* what, const Reverb& r, const ReverbWant& w) {
    for (int i = 0; i < 16; ++i)
        eq_at(what, "out", i, r.samples[i], w.head[i]);
    for (int i = 0; i < 4; ++i)
        eq_at(what, "out", 156 + i, r.samples[156 + i], w.tail[i]);
    eq_field(what, "sum", sum(r.samples, 160), w.sum);
    eq_field(what, "weighted sum", weighted_sum(r.samples, 160), w.weighted);
    exact_field(what, "lowPassLast[1]", r.rv.lowPassLast[1], w.lowPassLast);
    exact_field(what, "lowPassLast[0]", r.rv.lowPassLast[0], 5.0f);
    exact_field(what, "lowPassLast[2]", r.rv.lowPassLast[2], 7.0f);
    for (int j = 0; j < 3; ++j) {
        const SoundReverbDelay &c = r.rv.comb[3 + j], &a = r.rv.allPass[3 + j];
        eq_at(what, "comb writeOffset", j, c.writeOffset, w.combWrite[j]);
        eq_at(what, "comb readOffset", j, c.readOffset, w.combRead[j]);
        char name[64];
        std::snprintf(name, sizeof name, "comb[%d].last", j);
        exact_field(what, name, c.last, w.combLast[j]);
        eq_at(what, "allPass writeOffset", j, a.writeOffset, w.allPassWrite[j]);
        eq_at(what, "allPass readOffset", j, a.readOffset, w.allPassRead[j]);
        std::snprintf(name, sizeof name, "allPass[%d].last", j);
        exact_field(what, name, a.last, w.allPassLast[j]);
    }
}

void test_reverb() {
    // 160 samples advance each line 160 slots: the combs' write offsets end at 160 mod 3, 5, 7 = 1, 0, 6 slots and the
    // allpasses' at 160 mod 2, 3, 4 = 0, 1, 0, each read offset one slot on.
    const s32 combWrite[3] = {4, 0, 24}, combRead[3] = {8, 4, 0};
    const s32 allPassWrite[3] = {0, 4, 0}, allPassRead[3] = {4, 8, 4};
    Reverb r;

    // An impulse of 1000000, coloration 0.5, mix 0.5, damping 0.25, feedback 0.5, 0.4, 0.3, no predelay. Output 0 is
    // the dry 0.3 * 10^6 = 300000 (0.6 - 0.5 * 0.6, 0x1.333334p-2), output 1 is 0, and output 2 the first comb's
    // return: 10^6 through the allpasses -500000 and 250000, * 0.3 = 75000, low-passed 75000, the third allpass
    // -37500, * 0.3 = -11250.0004, -11250.
    {
        setup_reverb(r, 0.5f, 0.5f, 0.25f, 0.5f, 0.4f, 0.3f, 0);
        std::memset(r.samples, 0, sizeof r.samples);
        r.samples[0] = 1000000;
        HandleReverb(r.samples, &r.rv, 1);
        const ReverbWant w = {
            {300000, 0, -11250, -2812, 4921, 12480, 34057, 8514, 37284, -28928, -17779, -28632, -77400, -29475, -41617,
             14908},
            911380,
            20918634,
            {0, 0, 0, 0},
            0x1.8d68f4p-18f,
            {combWrite[0], combWrite[1], combWrite[2]},
            {combRead[0], combRead[1], combRead[2]},
            {0.0f, 0x1.ef2d24p-22f, 0.0f},
            {allPassWrite[0], allPassWrite[1], allPassWrite[2]},
            {allPassRead[0], allPassRead[1], allPassRead[2]},
            {0x1.006b0cp-20f, 0x1.4da028p-16f, 0x1.b70266p-12f},
        };
        check_reverb("HandleReverb impulse", r, w);
    }
    // A constant 1000, the same reverb: output 0 is the dry 300, output 2 adds the first comb's 1000 as above, -11.25.
    {
        setup_reverb(r, 0.5f, 0.5f, 0.25f, 0.5f, 0.4f, 0.3f, 0);
        for (s32& x : r.samples)
            x = 1000;
        HandleReverb(r.samples, &r.rv, 1);
        const ReverbWant w = {
            {300, 300, 288, 285, 290, 303, 337, 345, 383, 354, 336, 307, 230, 200, 159, 174},
            124834,
            11231849,
            {911, 911, 911, 911},
            0x1.fd8614p+10f,
            {combWrite[0], combWrite[1], combWrite[2]},
            {combRead[0], combRead[1], combRead[2]},
            {0x1.f4p+10f, 0x1.a0aaaap+10f, 0x1.652492p+10f},
            {allPassWrite[0], allPassWrite[1], allPassWrite[2]},
            {allPassRead[0], allPassRead[1], allPassRead[2]},
            {0x1.3e73ccp+13f, 0x1.3e73ccp+13f, 0x1.fd8614p+11f},
        };
        check_reverb("HandleReverb constant", r, w);
    }
    // Full scale: INT32_MAX (2^31 as a single) and INT32_MIN, coloration 0.5, mix 1 (no dry: 0.6 - 0.6), damping 0.9,
    // feedback 0.9 in each comb. The wet signal swings past both ends: from output 20 on, 129 outputs clamp at the
    // input's end and 4 at the other; fctiwz's asymmetry makes the two sums differ by 133.
    const struct {
        const char* what;
        s32 in;
        ReverbWant w;
        int atMax, atMin;
    } full[2] = {
        {"HandleReverb INT32_MAX",
         kMax,
         {{0, 0, -48318384, -91804928, -106783624, -91273424, 55561316, 216703616, 514659392, 637864448, 700551360,
           678983680, 389774912, 68895904, -406499584, -798406656},
          259644604139,
          25942971995465,
          {kMax, kMax, kMax, kMax},
          0x1.4f1dcp+37f,
          {combWrite[0], combWrite[1], combWrite[2]},
          {combRead[0], combRead[1], combRead[2]},
          {0x1.3ecc34p+34f, 0x1.35031ap+34f, 0x1.207cbep+34f},
          {allPassWrite[0], allPassWrite[1], allPassWrite[2]},
          {allPassRead[0], allPassRead[1], allPassRead[2]},
          {0x1.c920bp+36f, 0x1.c62b7ep+36f, 0x1.4bb278p+38f}},
         129,
         4},
        {"HandleReverb INT32_MIN",
         kMin,
         {{0, 0, 48318384, 91804928, 106783624, 91273424, -55561316, -216703616, -514659392, -637864448, -700551360,
           -678983680, -389774912, -68895904, 406499584, 798406656},
          -259644604272,
          -25942972007806,
          {kMin, kMin, kMin, kMin},
          -0x1.4f1dcp+37f,
          {combWrite[0], combWrite[1], combWrite[2]},
          {combRead[0], combRead[1], combRead[2]},
          {-0x1.3ecc34p+34f, -0x1.35031ap+34f, -0x1.207cbep+34f},
          {allPassWrite[0], allPassWrite[1], allPassWrite[2]},
          {allPassRead[0], allPassRead[1], allPassRead[2]},
          {-0x1.c920bp+36f, -0x1.c62b7ep+36f, -0x1.4bb278p+38f}},
         4,
         129},
    };
    for (const auto& f : full) {
        setup_reverb(r, 0.5f, 1.0f, 0.9f, 0.9f, 0.9f, 0.9f, 0);
        for (s32& x : r.samples)
            x = f.in;
        HandleReverb(r.samples, &r.rv, 1);
        check_reverb(f.what, r, f.w);
        int atMax = 0, atMin = 0, first = -1;
        for (int i = 0; i < 160; ++i) {
            atMax += r.samples[i] == kMax;
            atMin += r.samples[i] == kMin;
            if (first < 0 && (r.samples[i] == kMax || r.samples[i] == kMin))
                first = i;
        }
        eq_field(f.what, "outputs at INT32_MAX", atMax, f.atMax);
        eq_field(f.what, "outputs at INT32_MIN", atMin, f.atMin);
        eq_field(f.what, "first clamped output", first, 20);
    }
    // The impulse with a predelay of 120 frames. The console stores the predelay's next position to 0x1b8 bytes into
    // the predelay buffer (stw r29, 0x1b8(r30) at 803BF074, where preDelayCurrent[k] is 0x1b8(r28)), so
    // preDelayCurrent never moves: every sample swaps with preDelay[0], a one-sample delay, and preDelay[110] holds
    // the low word of &preDelay[1]. The wet outputs are the impulse's one later; the dry 300000 stays at output 0.
    {
        setup_reverb(r, 0.5f, 0.5f, 0.25f, 0.5f, 0.4f, 0.3f, 120);
        std::memset(r.samples, 0, sizeof r.samples);
        r.samples[0] = 1000000;
        HandleReverb(r.samples, &r.rv, 1);
        const ReverbWant w = {
            {300000, 0, 0, -11250, -2812, 4921, 12480, 34057, 8514, 37284, -28928, -17779, -28632, -77400, -29475,
             -41617},
            911380,
            21530014,
            {0, 0, 0, 0},
            0x1.163a8cp-17f,
            {combWrite[0], combWrite[1], combWrite[2]},
            {combRead[0], combRead[1], combRead[2]},
            {0x1.e848p-33f, 0.0f, 0.0f},
            {allPassWrite[0], allPassWrite[1], allPassWrite[2]},
            {allPassRead[0], allPassRead[1], allPassRead[2]},
            {0x1.9e7662p-19f, 0x1.3651eap-16f, 0x1.06b88cp-11f},
        };
        check_reverb("HandleReverb predelay", r, w);
        exact("HandleReverb predelay preDelay[0]", r.preDelay[0], 0.0f);
        uint32_t word;
        std::memcpy(&word, &r.preDelay[110], sizeof word);
        eq("HandleReverb predelay preDelay[110]", word,
           static_cast<uint32_t>(reinterpret_cast<uintptr_t>(r.preDelay + 1)));
        eq("HandleReverb predelay preDelayCurrent[1] stays",
           reinterpret_cast<uintptr_t>(r.rv.preDelayCurrent[1]) == reinterpret_cast<uintptr_t>(r.preDelay), 1);
        for (int i = 1; i < 120; ++i)
            if (i != 110)
                exact("HandleReverb predelay preDelay[1..119] untouched", r.preDelay[i], 0.0f);
    }
    // Short predelay (<= 110 frames): the stray 0x1b8 write at float index 110 is guarded so a short buffer never
    // overflows, while the one-sample predelay audio output stays identical.
    {
        setup_reverb(r, 0.5f, 0.5f, 0.25f, 0.5f, 0.4f, 0.3f, 8);
        f32 short_buf[12];
        for (int i = 0; i < 8; ++i)
            short_buf[i] = 0.0f;
        for (int i = 8; i < 12; ++i)
            short_buf[i] = 12345.0f;
        r.rv.preDelay[1] = short_buf;
        r.rv.preDelayCurrent[1] = short_buf;
        std::memset(r.samples, 0, sizeof r.samples);
        r.samples[0] = 1000000;
        HandleReverb(r.samples, &r.rv, 1);
        eq_at("HandleReverb short predelay", "out", 0, r.samples[0], 300000);
        eq_at("HandleReverb short predelay", "out", 3, r.samples[3], -11250);
        eq_field("HandleReverb short predelay", "sum", sum(r.samples, 160), 911380);
        eq_field("HandleReverb short predelay", "weighted sum", weighted_sum(r.samples, 160), 21530014);
        for (int i = 8; i < 12; ++i)
            exact_field("HandleReverb short predelay", "sentinel", short_buf[i], 12345.0f);
    }
}

} // namespace

void preburst_asm::test_musyx() {
    test_do_src();
    test_crosstalk();
    test_reverb();
}
