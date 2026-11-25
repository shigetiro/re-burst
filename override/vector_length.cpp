// sonar-override: psov3 .text:0x803D8BD8 portability
// The assembly line for line, onto the console's floating point (sonarlib's porting model, Inline assembly). The
// length is the reciprocal estimate of the square root's reciprocal estimate, about 12 bits, as the console has it.
#include <sonar/legacy/math.h>

f32 vector_length(const Vec *v) {
    const Vec *r3 = v;
    double f0, f1, f2;

    f0 = sl_fp_lfs(SL_PS_EA(r3, 0x0)); // lfs f0, 0x0(r3)
    f1 = sl_fp_lfs(SL_PS_EA(r3, 0x4)); // lfs f1, 0x4(r3)
    f0 = sl_fp_muls(f0, f0);          // fmuls f0, f0, f0
    f2 = sl_fp_lfs(SL_PS_EA(r3, 0x8)); // lfs f2, 0x8(r3)
    f0 = sl_fp_madds(f1, f1, f0);     // fmadds f0, f1, f1, f0
    f1 = sl_fp_madds(f2, f2, f0);     // fmadds f1, f2, f2, f0
    f1 = sl_fp_frsqrte(f1);           // frsqrte f1, f1
    f1 = sl_fp_fres(f1);              // fres f1, f1
    return (f32)f1;
}
