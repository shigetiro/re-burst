// sonar-override: psov3 .text:0x803D9990 portability
// The assembly line for line, onto the console's paired singles (sonarlib's porting model, Inline assembly). It is
// transform_point_by_current_matrix with rotation_zero's 0 in place of the point's w, so the translation drops out.
#include <sonar/legacy_math.h>

void rotate_vector_by_current_matrix(const Vec *src, Vec *dst) {
    const Vec *r3 = src;
    Vec *r4 = dst;
    void *r5;
    sl_ps f0, f1, f2, f3, f4, f5, f6, f7, f8, f9, f10;

                                                            // lis r5, current_matrix@ha
    f6 = sl_ps_load(SL_EA(r3, 0x0));                        // psq_l f6, 0x0(r3), 0, qr0
    f7 = sl_ps_load1(SL_EA(r3, 0x8));                       // psq_l f7, 0x8(r3), 1, qr0
    r5 = &current_matrix;                                   // addi r5, r5, current_matrix@l
    r5 = (void *)*(uaddr *)r5;                              // lwz r5, 0x0(r5)
    f8 = sl_ps_fill(sl_fp_lfs(SL_EA(rotation_zero, 0x0)));  // lfs f8, rotation_zero@sda21(r0)
    f7 = sl_ps_merge00(f7, f8);                             // ps_merge00 f7, f7, f8
    f0 = sl_ps_load(SL_EA(r5, 0x0));                        // psq_l f0, 0x0(r5), 0, qr0
    f1 = sl_ps_load(SL_EA(r5, 0x8));                        // psq_l f1, 0x8(r5), 0, qr0
    f8 = sl_ps_mul(f0, f6);                                 // ps_mul f8, f0, f6
    f2 = sl_ps_load(SL_EA(r5, 0x10));                       // psq_l f2, 0x10(r5), 0, qr0
    f8 = sl_ps_madd(f1, f7, f8);                            // ps_madd f8, f1, f7, f8
    f3 = sl_ps_load(SL_EA(r5, 0x18));                       // psq_l f3, 0x18(r5), 0, qr0
    f8 = sl_ps_sum0(f8, f8, f8);                            // ps_sum0 f8, f8, f8, f8
    f4 = sl_ps_load(SL_EA(r5, 0x20));                       // psq_l f4, 0x20(r5), 0, qr0
    f9 = sl_ps_mul(f2, f6);                                 // ps_mul f9, f2, f6
    f5 = sl_ps_load(SL_EA(r5, 0x28));                       // psq_l f5, 0x28(r5), 0, qr0
    f9 = sl_ps_madd(f3, f7, f9);                            // ps_madd f9, f3, f7, f9
    sl_ps_store1(SL_EA(r4, 0x0), f8);                       // psq_st f8, 0x0(r4), 1, qr0
    f9 = sl_ps_sum0(f9, f9, f9);                            // ps_sum0 f9, f9, f9, f9
    f10 = sl_ps_mul(f4, f6);                                // ps_mul f10, f4, f6
    sl_ps_store1(SL_EA(r4, 0x4), f9);                       // psq_st f9, 0x4(r4), 1, qr0
    f10 = sl_ps_madd(f5, f7, f10);                          // ps_madd f10, f5, f7, f10
    f10 = sl_ps_sum0(f10, f10, f10);                        // ps_sum0 f10, f10, f10, f10
    sl_ps_store1(SL_EA(r4, 0x8), f10);                      // psq_st f10, 0x8(r4), 1, qr0
}
