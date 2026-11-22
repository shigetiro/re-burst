// sonar-override: psov3 .text:0x803D9B2C portability
// The assembly line for line, onto the console's paired singles (sonarlib's porting model, Inline assembly). It copies
// the top 0x30 bytes up through qr0, so a denormal is stored as a zero of its sign, and checks no limit.
#include <sonar/legacy_math.h>

s32 push_matrix(void) {
    GC_Mtx **r4;
    f32 *r3, *r5;
    sl_ps f0, f1, f2, f3, f4, f5;

                                                 // lis r4, current_matrix@ha
    r4 = &current_matrix;                        // addi r4, r4, current_matrix@l
    r3 = (f32 *)*r4;                             // lwz r3, 0x0(r4)
    r5 = SL_EA(r3, 0x30);                        // addi r5, r3, 0x30
    f0 = sl_ps_load(SL_EA(r3, 0x0));             // psq_l f0, 0x0(r3), 0, qr0
    r3 = SL_EA(r3, 0x8); f1 = sl_ps_load(r3);    // psq_lu f1, 0x8(r3), 0, qr0
    *r4 = (GC_Mtx *)r5;                          // stw r5, 0x0(r4)
    r3 = SL_EA(r3, 0x8); f2 = sl_ps_load(r3);    // psq_lu f2, 0x8(r3), 0, qr0
    sl_ps_store(SL_EA(r5, 0x0), f0);             // psq_st f0, 0x0(r5), 0, qr0
    r3 = SL_EA(r3, 0x8); f3 = sl_ps_load(r3);    // psq_lu f3, 0x8(r3), 0, qr0
    r5 = SL_EA(r5, 0x8); sl_ps_store(r5, f1);    // psq_stu f1, 0x8(r5), 0, qr0
    r3 = SL_EA(r3, 0x8); f4 = sl_ps_load(r3);    // psq_lu f4, 0x8(r3), 0, qr0
    r5 = SL_EA(r5, 0x8); sl_ps_store(r5, f2);    // psq_stu f2, 0x8(r5), 0, qr0
    r3 = SL_EA(r3, 0x8); f5 = sl_ps_load(r3);    // psq_lu f5, 0x8(r3), 0, qr0
    r5 = SL_EA(r5, 0x8); sl_ps_store(r5, f3);    // psq_stu f3, 0x8(r5), 0, qr0
    r5 = SL_EA(r5, 0x8); sl_ps_store(r5, f4);    // psq_stu f4, 0x8(r5), 0, qr0
                                                 // li r3, 0x1: the return value, below, as r3 is a pointer here
    r5 = SL_EA(r5, 0x8); sl_ps_store(r5, f5);    // psq_stu f5, 0x8(r5), 0, qr0
    return 1;                                    // blr, with r3 = 1
}
