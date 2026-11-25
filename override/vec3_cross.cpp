// sonar-override: psov3 .text:0x803D8A18 portability
// The assembly line for line, onto the console's floating point (sonarlib's porting model, Inline assembly). The
// squared length is summed by the double fmadd, and the length is the reciprocal estimate of the square root's
// reciprocal estimate, about 12 bits, as the console has it.
#include <sonar/legacy/math.h>

f32 vec3_cross(const Vec *a, const Vec *b, Vec *out) {
    const Vec *r3 = a;
    const Vec *r4 = b;
    Vec *r5 = out;
    double f0, f1, f2, f4, f5, f6, f7, f8, f9, f10;

    f8 = sl_fp_lfs(SL_PS_EA(r4, 0x4)); // lfs f8, 0x4(r4)
    f6 = sl_fp_lfs(SL_PS_EA(r3, 0x8)); // lfs f6, 0x8(r3)
    f0 = sl_fp_muls(f8, f6);         // fmuls f0, f8, f6
    f5 = sl_fp_lfs(SL_PS_EA(r3, 0x4)); // lfs f5, 0x4(r3)
    f9 = sl_fp_lfs(SL_PS_EA(r4, 0x8)); // lfs f9, 0x8(r4)
    f0 = sl_fp_msubs(f9, f5, f0);    // fmsubs f0, f9, f5, f0
    f4 = sl_fp_lfs(SL_PS_EA(r3, 0x0)); // lfs f4, 0x0(r3)
    f1 = sl_fp_muls(f9, f4);         // fmuls f1, f9, f4
    f7 = sl_fp_lfs(SL_PS_EA(r4, 0x0)); // lfs f7, 0x0(r4)
    f1 = sl_fp_msubs(f7, f6, f1);    // fmsubs f1, f7, f6, f1
    sl_fp_stfs(SL_PS_EA(r5, 0x0), f0); // stfs f0, 0x0(r5)
    f2 = sl_fp_muls(f7, f5);         // fmuls f2, f7, f5
    sl_fp_stfs(SL_PS_EA(r5, 0x4), f1); // stfs f1, 0x4(r5)
    f2 = sl_fp_msubs(f8, f4, f2);    // fmsubs f2, f8, f4, f2
    f10 = sl_fp_muls(f0, f0);        // fmuls f10, f0, f0
    sl_fp_stfs(SL_PS_EA(r5, 0x8), f2); // stfs f2, 0x8(r5)
    f10 = sl_fp_madd(f1, f1, f10);   // fmadd f10, f1, f1, f10
    f10 = sl_fp_madd(f2, f2, f10);   // fmadd f10, f2, f2, f10
    f1 = sl_fp_frsqrte(f10);         // frsqrte f1, f10
    f1 = sl_fp_fres(f1);             // fres f1, f1
    return (f32)f1;
}
