// sonar-override: psov3 .text:0x803BF698 portability
// Typed-float C implementation of do_src2 using exact single-precision helpers (sonar/legacy/fp.h). Keeps the console's
// arithmetic and rlwinm(posLo, 7, 21, 27) filter-table indexing bit for bit.
#include <sonar/legacy/math.h>

void do_src2(_SND_CHORUS_SRCINFO *src) {
    uint32_t posLo = src->posLo;
    uint32_t posHi = src->posHi;
    const uint32_t pitchLo = src->pitchLo;
    const uint32_t trigger = src->trigger;
    const uint32_t target = src->target;
    const s32 *const smpBase = src->smpBase;
    s32 *const dest = src->dest;
    s32 *const old = src->old;

    f32 f1 = (f32)old[0];
    f32 f2 = (f32)old[1];
    f32 f3 = (f32)old[2];
    f32 f4 = (f32)smpBase[posHi];

    for (int i = 0; i < 160; ++i) {
        const float *const t = rsmpTab12khz + (sl_int_rlwinm(posLo, 7, 21, 27) >> 2);
        const uint32_t nextPosLo = posLo + pitchLo;
        const int carry = nextPosLo < posLo;
        posLo = nextPosLo;
        ++posHi;

        f32 acc = sl_fp_muls_f(f1, t[0]);
        acc = sl_fp_madds_f(f2, t[1], acc);
        acc = sl_fp_madds_f(f3, t[2], acc);
        acc = sl_fp_madds_f(f4, t[3], acc);
        dest[i] = sl_fp_fctiwz_i32((double)acc);

        if (posHi == trigger)
            posHi = target;
        if (!carry) {
            f1 = f2;
            f2 = f3;
            f3 = f4;
        } else {
            f1 = f3;
            f2 = f4;
            f3 = (f32)smpBase[posHi];
            if (++posHi == trigger)
                posHi = target;
        }
        if (i < 159)
            f4 = (f32)smpBase[posHi];
    }

    old[0] = sl_fp_fctiwz_i32((double)f1);
    old[1] = sl_fp_fctiwz_i32((double)f2);
    old[2] = sl_fp_fctiwz_i32((double)f3);
    src->posLo = posLo;
    src->posHi = posHi;
}
