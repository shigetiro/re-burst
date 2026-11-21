// sonar-override: psov3 .text:0x803E1CA4 portability
// The assembly line for line (sonarlib's porting model, Inline assembly). It returns the sine in f1 and the cosine in
// f2, which C cannot: the static below returns both, for rotate_current_matrix_x_ps, and the function returns f1.
#include <sonar/legacy_math.h>

// f1 and f2 as TObjPlayer__sub_803E1CA4 leaves them: sin_cos_table's pair for the angle's low 16 bits.
static void TObjPlayer__sub_803E1CA4_f1_f2(int32_t r3, sl_ps &f1, sl_ps &f2) {
    SinCosPair *r5;
    SinCosPair *r6;

                                                                     // lis r5, sin_cos_table@ha
                                                                     // addi r5, r5, sin_cos_table@l
    r5 = sin_cos_table;                                              // lwz r5, 0x0(r5)
    r6 = (SinCosPair *)((char *)r5 + sl_int_rlwinm(r3, 3, 13, 28)); // clrlslwi r6, r3, 16, 3
                                                                     // add r6, r5, r6
    f1 = sl_ps_fill(sl_fp_lfs(SL_EA(r6, 0x0)));                      // lfs f1, 0x0(r6)
    f2 = sl_ps_fill(sl_fp_lfs(SL_EA(r6, 0x4)));                      // lfs f2, 0x4(r6)
}

f32 TObjPlayer__sub_803E1CA4(s32 angle) {
    sl_ps f1, f2;

    TObjPlayer__sub_803E1CA4_f1_f2(angle, f1, f2);
    return (f32)f1.ps0;
}
