// sonar-override: psov3 .text:0x803E1C40 portability
// The assembly line for line, onto the console's paired singles (sonarlib's porting model, Inline assembly). Each row's
// translation is summed in pairs, (m0 * x + m2 * z) + (m1 * y + m3 * 1), as the lanes add, not left to right.
#include <sonar/legacy/math.h>

void translate_current_matrix_ps(f32 x, f32 y, f32 z) {
    saddr *r4;
    f32 *r5;
    sl_ps f0, f1 = sl_ps_fill(x), f2 = sl_ps_fill(y), f3 = sl_ps_fill(z), f4, f5, f6, f7, f8, f9, f10, f11, f12, f13;

    f0 = sl_ps_fill(sl_fp_lfs(SL_PS_EA(translate_matrix_ps_constants, 0x4))); // lfs f0, translate_matrix_ps_constants+0x4@sda21(r0)
                                                          // lis r4, current_matrix@ha
    f6 = sl_ps_merge00(f1, f2);                           // ps_merge00 f6, f1, f2
    r4 = (saddr *)&current_matrix; // addi r4, r4, current_matrix@l
    f7 = sl_ps_merge00(f3, f0);                           // ps_merge00 f7, f3, f0
    r5 = (f32 *)*r4;                                      // lwz r5, 0x0(r4)
    f0 = sl_ps_load(SL_PS_EA(r5, 0x0));                   // psq_l f0, 0x0(r5), 0, qr0
    f1 = sl_ps_load(SL_PS_EA(r5, 0x8));                   // psq_l f1, 0x8(r5), 0, qr0
    f2 = sl_ps_load(SL_PS_EA(r5, 0x10));                  // psq_l f2, 0x10(r5), 0, qr0
    f8 = sl_ps_mul(f0, f6);                               // ps_mul f8, f0, f6
    f3 = sl_ps_load(SL_PS_EA(r5, 0x18));                  // psq_l f3, 0x18(r5), 0, qr0
    f10 = sl_ps_mul(f2, f6);                              // ps_mul f10, f2, f6
    f4 = sl_ps_load(SL_PS_EA(r5, 0x20));                  // psq_l f4, 0x20(r5), 0, qr0
    f5 = sl_ps_load(SL_PS_EA(r5, 0x28));                  // psq_l f5, 0x28(r5), 0, qr0
    f12 = sl_ps_mul(f4, f6);                              // ps_mul f12, f4, f6
    f8 = sl_ps_madd(f1, f7, f8);                          // ps_madd f8, f1, f7, f8
    f10 = sl_ps_madd(f3, f7, f10);                        // ps_madd f10, f3, f7, f10
    f12 = sl_ps_madd(f5, f7, f12);                        // ps_madd f12, f5, f7, f12
    f9 = sl_ps_sum0(f8, f8, f8);                          // ps_sum0 f9, f8, f8, f8
    f11 = sl_ps_sum0(f10, f10, f10);                      // ps_sum0 f11, f10, f10, f10
    f13 = sl_ps_sum0(f12, f12, f12);                      // ps_sum0 f13, f12, f12, f12
    sl_ps_store1(SL_PS_EA(r5, 0xc), f9);                  // psq_st f9, 0xc(r5), 1, qr0
    sl_ps_store1(SL_PS_EA(r5, 0x1c), f11);                // psq_st f11, 0x1c(r5), 1, qr0
    sl_ps_store1(SL_PS_EA(r5, 0x2c), f13);                // psq_st f13, 0x2c(r5), 1, qr0
}
