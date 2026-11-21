// sonar-override: psov3 .text:0x803E1CC4 portability
// The assembly line for line, onto the console's paired singles (sonarlib's porting model, Inline assembly). The call
// returns the sine and the cosine in f1 and f2 (TObjPlayer__sub_803E1CA4's static); fneg, a double instruction,
// negates ps0 alone.
#include <sonar/legacy_math.h>

void rotate_current_matrix_x_ps(s32 angle) {
    int32_t r3 = angle;
    f32 *r4;
    sl_ps f0, f1, f2, f3, f8, f9;

                                                // mflr r4
    TObjPlayer__sub_803E1CA4_f1_f2(r3, f1, f2); // bl TObjPlayer__sub_803E1CA4
                                                // mtlr r4
    f9 = sl_ps_merge00(f1, f2);                 // ps_merge00 f9, f1, f2
    f1.ps0 = -f1.ps0;                           // fneg f1, f1
    f8 = sl_ps_merge00(f2, f1);                 // ps_merge00 f8, f2, f1
                                                // lis r4, current_matrix@ha
                                                // addi r4, r4, current_matrix@l
    r4 = (f32 *)current_matrix;                 // lwz r4, 0x0(r4)
    f0 = sl_ps_load(SL_EA(r4, 0x4));            // psq_l f0, 0x4(r4), 0, qr0
    f1 = sl_ps_load(SL_EA(r4, 0x14));           // psq_l f1, 0x14(r4), 0, qr0
    f2 = sl_ps_load(SL_EA(r4, 0x24));           // psq_l f2, 0x24(r4), 0, qr0
    f3 = sl_ps_muls0(f8, f0);                   // ps_muls0 f3, f8, f0
    f0 = sl_ps_madds1(f9, f0, f3);              // ps_madds1 f0, f9, f0, f3
    f3 = sl_ps_muls0(f8, f1);                   // ps_muls0 f3, f8, f1
    f1 = sl_ps_madds1(f9, f1, f3);              // ps_madds1 f1, f9, f1, f3
    f3 = sl_ps_muls0(f8, f2);                   // ps_muls0 f3, f8, f2
    f2 = sl_ps_madds1(f9, f2, f3);              // ps_madds1 f2, f9, f2, f3
    sl_ps_store(SL_EA(r4, 0x4), f0);            // psq_st f0, 0x4(r4), 0, qr0
    sl_ps_store(SL_EA(r4, 0x14), f1);           // psq_st f1, 0x14(r4), 0, qr0
    sl_ps_store(SL_EA(r4, 0x24), f2);           // psq_st f2, 0x24(r4), 0, qr0
}
