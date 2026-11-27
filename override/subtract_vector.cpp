// sonar-override: psov3 .text:0x803D9370 portability
// The assembly line for line, onto the console's paired singles (sonarlib's porting model, Inline assembly). r3 is
// never written, so it returns v.
#include <sonar/legacy/math.h>

Vec *subtract_vector(Vec *v, const Vec *sub) {
    Vec *r3 = v;
    const Vec *r4 = sub;
    sl_ps f0, f1, f2, f3;

    f0 = sl_ps_load(SL_PS_EA(r3, 0x0)); // psq_l f0, 0x0(r3), 0, qr0
    f2 = sl_ps_load(SL_PS_EA(r4, 0x0)); // psq_l f2, 0x0(r4), 0, qr0
    f1 = sl_ps_load1(SL_PS_EA(r3, 0x8)); // psq_l f1, 0x8(r3), 1, qr0
    f0 = sl_ps_sub(f0, f2);           // ps_sub f0, f0, f2
    f3 = sl_ps_load1(SL_PS_EA(r4, 0x8)); // psq_l f3, 0x8(r4), 1, qr0
    f1 = sl_ps_sub(f1, f3);           // ps_sub f1, f1, f3
    sl_ps_store(SL_PS_EA(r3, 0x0), f0); // psq_st f0, 0x0(r3), 0, qr0
    sl_ps_store1(SL_PS_EA(r3, 0x8), f1); // psq_st f1, 0x8(r3), 1, qr0
    return r3;                           // blr
}
