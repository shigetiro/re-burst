// sonar-override: psov3 .text:0x803BED6C portability
// Typed-float C implementation of DoCrossTalk using exact single-precision helpers (sonar/legacy/fp.h). Keeps the
// console's arithmetic bit for bit: right-channel weights scaled by 0.6f (value0_6) and round-to-nearest-even (fctiw).
#include <sonar/legacy/fp.h>

void DoCrossTalk(s32 *a, s32 *b, f32 start, f32 end) {
    const f32 c0_6 = value0_6;
    const f32 start06 = sl_fp_muls_f(start, c0_6);
    const f32 end06 = sl_fp_muls_f(end, c0_6);

    for (int i = 0; i < 160; ++i) {
        const f32 fa = (f32)a[i];
        const f32 fb = (f32)b[i];
        const f32 outA = sl_fp_adds_f(sl_fp_muls_f(fa, end), sl_fp_muls_f(fb, start));
        const f32 outB = sl_fp_adds_f(sl_fp_muls_f(fa, start06), sl_fp_muls_f(fb, end06));
        a[i] = sl_fp_fctiw_i32((double)outA);
        b[i] = sl_fp_fctiw_i32((double)outB);
    }
}
