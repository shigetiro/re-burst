// sonar-override: psov3 .text:0x803D89C0 portability
// The assembly line for line, onto the console's floating point (sonarlib's porting model, Inline assembly): the first
// product rounded to single, the other two fused into the sum.
#include <sonar/legacy/math.h>

f32 vec3_dot(const Vec *a, const Vec *b) {
    const Vec *r3 = a;
    const Vec *r4 = b;
    double f0, f1, f2, f3, f4, f5;

    f0 = sl_fp_lfs(SL_PS_EA(r3, 0x0)); // lfs f0, 0x0(r3)
    f3 = sl_fp_lfs(SL_PS_EA(r4, 0x0)); // lfs f3, 0x0(r4)
    f0 = sl_fp_muls(f3, f0);        // fmuls f0, f3, f0
    f1 = sl_fp_lfs(SL_PS_EA(r3, 0x4)); // lfs f1, 0x4(r3)
    f4 = sl_fp_lfs(SL_PS_EA(r4, 0x4)); // lfs f4, 0x4(r4)
    f0 = sl_fp_madds(f1, f4, f0);   // fmadds f0, f1, f4, f0
    f2 = sl_fp_lfs(SL_PS_EA(r3, 0x8)); // lfs f2, 0x8(r3)
    f5 = sl_fp_lfs(SL_PS_EA(r4, 0x8)); // lfs f5, 0x8(r4)
    f1 = sl_fp_madds(f2, f5, f0);   // fmadds f1, f2, f5, f0
    return (f32)f1;
}
