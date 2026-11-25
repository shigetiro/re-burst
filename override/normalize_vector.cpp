// sonar-override: psov3 .text:0x803D97B4 portability
// The assembly line for line, onto the console's floating point (sonarlib's porting model, Inline assembly). It scales
// by frsqrte's estimate, about 12 bits, and returns the length as fres of that estimate, as the console has them.
#include <sonar/legacy/math.h>

f32 normalize_vector(Vec *v) {
    Vec *r3 = v;
    double f0, f1, f2, f3, f4;

    f2 = sl_fp_lfs(SL_PS_EA(r3, 0x0)); // lfs f2, 0x0(r3)
    f3 = sl_fp_lfs(SL_PS_EA(r3, 0x4)); // lfs f3, 0x4(r3)
    f0 = sl_fp_muls(f2, f2);          // fmuls f0, f2, f2
    f4 = sl_fp_lfs(SL_PS_EA(r3, 0x8)); // lfs f4, 0x8(r3)
    f0 = sl_fp_madds(f3, f3, f0);     // fmadds f0, f3, f3, f0
    f1 = sl_fp_madds(f4, f4, f0);     // fmadds f1, f4, f4, f0
    f0 = sl_fp_frsqrte(f1);           // frsqrte f0, f1
    f2 = sl_fp_muls(f0, f2);          // fmuls f2, f0, f2
    sl_fp_stfs(SL_PS_EA(r3, 0x0), f2); // stfs f2, 0x0(r3)
    f3 = sl_fp_muls(f0, f3);          // fmuls f3, f0, f3
    sl_fp_stfs(SL_PS_EA(r3, 0x4), f3); // stfs f3, 0x4(r3)
    f4 = sl_fp_muls(f0, f4);          // fmuls f4, f0, f4
    sl_fp_stfs(SL_PS_EA(r3, 0x8), f4); // stfs f4, 0x8(r3)
    f1 = sl_fp_fres(f0);              // fres f1, f0
    return (f32)f1;
}
