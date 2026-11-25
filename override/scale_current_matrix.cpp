// sonar-override: psov3 .text:0x803D9BA0 portability
// The assembly line for line, onto the console's paired singles (sonarlib's porting model, Inline assembly). The z
// column is scaled by the double fmul, exact for two singles, and psq_st truncates the product to a single.
#include <sonar/legacy/math.h>

void scale_current_matrix(const f32 *v) {
    const f32 *r3 = v;
    GC_Mtx **r4;
    f32 *r5;
    sl_ps f0, f1, f2, f3, f4, f5, f6, f7, f8, f9;

    f0 = sl_ps_load(SL_PS_EA(r3, 0x0)); // psq_l f0, 0x0(r3), 0, qr0
                                       // lis r4, current_matrix@ha
    f1 = sl_ps_load1(SL_PS_EA(r3, 0x8)); // psq_l f1, 0x8(r3), 1, qr0
    r4 = &current_matrix; // addi r4, r4, current_matrix@l
    r5 = (f32 *)*r4;                   // lwz r5, 0x0(r4)
    f2 = sl_ps_load(SL_PS_EA(r5, 0x0)); // psq_l f2, 0x0(r5), 0, qr0
    f4 = sl_ps_mul(f0, f2);            // ps_mul f4, f0, f2
    f3 = sl_ps_load1(SL_PS_EA(r5, 0x8)); // psq_l f3, 0x8(r5), 1, qr0
    f5.ps0 = f1.ps0 * f3.ps0;          // fmul f5, f1, f3
    f6 = sl_ps_load(SL_PS_EA(r5, 0x10)); // psq_l f6, 0x10(r5), 0, qr0
    f7 = sl_ps_load1(SL_PS_EA(r5, 0x18)); // psq_l f7, 0x18(r5), 1, qr0
    sl_ps_store(SL_PS_EA(r5, 0x0), f4); // psq_st f4, 0x0(r5), 0, qr0
    f8 = sl_ps_mul(f0, f6);            // ps_mul f8, f0, f6
    sl_ps_store1(SL_PS_EA(r5, 0x8), f5); // psq_st f5, 0x8(r5), 1, qr0
    f9.ps0 = f1.ps0 * f7.ps0;          // fmul f9, f1, f7
    f2 = sl_ps_load(SL_PS_EA(r5, 0x20)); // psq_l f2, 0x20(r5), 0, qr0
    f3 = sl_ps_load1(SL_PS_EA(r5, 0x28)); // psq_l f3, 0x28(r5), 1, qr0
    sl_ps_store(SL_PS_EA(r5, 0x10), f8); // psq_st f8, 0x10(r5), 0, qr0
    sl_ps_store1(SL_PS_EA(r5, 0x18), f9); // psq_st f9, 0x18(r5), 1, qr0
    f4 = sl_ps_mul(f0, f2);            // ps_mul f4, f0, f2
    f5.ps0 = f1.ps0 * f3.ps0;          // fmul f5, f1, f3
    sl_ps_store(SL_PS_EA(r5, 0x20), f4); // psq_st f4, 0x20(r5), 0, qr0
    sl_ps_store1(SL_PS_EA(r5, 0x28), f5); // psq_st f5, 0x28(r5), 1, qr0
}
