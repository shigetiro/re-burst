// sonar-override: psov3 .text:0x803BF698 portability
// The assembly line for line (sonarlib's porting model, Inline assembly). Each output steps one input sample, and two
// where addc carries out of posLo, which mcrxr moves into cr0's EQ bit. Kept as the console runs it: rlwinm at
// 803BF744 picks the rsmpTab12khz entry from posLo's top 3 and low 4 bits, not its top 7. A register that holds
// integers and addresses in turn is a local for each, the pointer one suffixed _p.
#include <sonar/legacy_math.h>

void do_src2(void *src) {
    ChorusSrcInfo_803BFBF0 *r3 = (ChorusSrcInfo_803BFBF0 *)src;
    uint32_t r4, r5, r6, r7, r8, r9, r10, r11, r27, r28, r29;
    int32_t r26;
    s32 *r9_p;
    float *r10_p, *r12;
    char *r30, *r31;
    double f1, f2, f3, f4, f5, f6, f7, f8, f9, f10;
    uint32_t xer_ca, cr0, ctr; // cr0 as its four bits: LT 8, GT 4, EQ 2, SO 1
    uint32_t stack[0x28 / 4];  // the frame's words by offset, of which 0x8 to 0x27 are four doublewords

    r4 = r3->posLo;                           // lwz r4, 0xc(r3)
    r5 = r3->posHi;                           // lwz r5, 0x10(r3)
    r6 = r3->pitchLo;                         // lwz r6, 0x14(r3)
    r8 = r3->trigger;                         // lwz r8, 0x1c(r3)
    r7 = r3->target;                          // lwz r7, 0x20(r3)
    r31 = (char *)r3->smpBase;                // lwz r31, 0x4(r3)
    r30 = (char *)r3->dest;                   // lwz r30, 0x0(r3)
    r9_p = r3->old;                           // lwz r9, 0x8(r3)
    r10 = 0x43300000;                         // lis r10, 0x4330
    stack[0x8 / 4] = r10;                     // stw r10, 0x8(r1)
    stack[0x10 / 4] = r10;                    // stw r10, 0x10(r1)
    stack[0x18 / 4] = r10;                    // stw r10, 0x18(r1)
    stack[0x20 / 4] = r10;                    // stw r10, 0x20(r1)
                                              // lis r10, i2fMagic@ha
    f9 = i2fMagic;                            // lfd f9, i2fMagic@l(r10)
    r10 = r5 << 2;                            // slwi r10, r5, 2
    r11 = *(uint32_t *)SL_EA(r9_p, 0x0);      // lwz r11, 0x0(r9)
    r29 = *(uint32_t *)SL_EA(r9_p, 0x4);      // lwz r29, 0x4(r9)
    r28 = *(uint32_t *)SL_EA(r9_p, 0x8);      // lwz r28, 0x8(r9)
    r27 = *(uint32_t *)SL_EA(r31, r10);       // lwzx r27, r31, r10
    r11 = r11 ^ 0x80000000;                   // xoris r11, r11, 0x8000
    r29 = r29 ^ 0x80000000;                   // xoris r29, r29, 0x8000
    stack[0xc / 4] = r11;                     // stw r11, 0xc(r1)
    r28 = r28 ^ 0x80000000;                   // xoris r28, r28, 0x8000
    stack[0x14 / 4] = r29;                    // stw r29, 0x14(r1)
    r27 = r27 ^ 0x80000000;                   // xoris r27, r27, 0x8000
    stack[0x1c / 4] = r28;                    // stw r28, 0x1c(r1)
    f1 = sl_fp_from_words(stack[0x8 / 4], stack[0xc / 4]);   // lfd f1, 0x8(r1)
    stack[0x24 / 4] = r27;                    // stw r27, 0x24(r1)
    f2 = sl_fp_from_words(stack[0x10 / 4], stack[0x14 / 4]); // lfd f2, 0x10(r1)
    f1 = sl_fp_subs(f1, f9);                  // fsubs f1, f1, f9
    f3 = sl_fp_from_words(stack[0x18 / 4], stack[0x1c / 4]); // lfd f3, 0x18(r1)
    f2 = sl_fp_subs(f2, f9);                  // fsubs f2, f2, f9
    f4 = sl_fp_from_words(stack[0x20 / 4], stack[0x24 / 4]); // lfd f4, 0x20(r1)
    f3 = sl_fp_subs(f3, f9);                  // fsubs f3, f3, f9
    f4 = sl_fp_subs(f4, f9);                  // fsubs f4, f4, f9
    r26 = -0x4;                               // li r26, -0x4
                                              // lis r12, rsmpTab12khz@ha
    r12 = rsmpTab12khz;                       // addi r12, r12, rsmpTab12khz@l
    r9 = 0xa0;                                // li r9, 0xa0
    ctr = r9;                                 // mtctr r9
L_803BF744:
    r10 = sl_int_rlwinm(r4, 7, 21, 27);       // rlwinm r10, r4, 7, 21, 27
    xer_ca = r4 + r6 < r4;                    // addc r4, r4, r6
    r4 = r4 + r6;
    r10_p = SL_EA(r12, r10);                  // add r10, r10, r12
    cr0 = xer_ca << 1;                        // mcrxr cr0: XER's SO and OV are clear
    xer_ca = 0;
    r5 = r5 + 0x1;                            // addi r5, r5, 0x1
    f5 = sl_fp_lfs(SL_EA(r10_p, 0x0));        // lfs f5, 0x0(r10)
    if (cr0 & 2)                              // beq .L_803BF7C0
        goto L_803BF7C0;
    f6 = sl_fp_lfs(SL_EA(r10_p, 0x4));        // lfs f6, 0x4(r10)
    f10 = sl_fp_muls(f1, f5);                 // fmuls f10, f1, f5
    cr0 = (int32_t)r5 < (int32_t)r8 ? 8 : (int32_t)r5 > (int32_t)r8 ? 4 : 2; // cmpw r5, r8
    f1 = f2;                                  // fmr f1, f2
    f7 = sl_fp_lfs(SL_EA(r10_p, 0x8));        // lfs f7, 0x8(r10)
    f10 = sl_fp_madds(f2, f6, f10);           // fmadds f10, f2, f6, f10
    f2 = f3;                                  // fmr f2, f3
    f8 = sl_fp_lfs(SL_EA(r10_p, 0xc));        // lfs f8, 0xc(r10)
    f10 = sl_fp_madds(f3, f7, f10);           // fmadds f10, f3, f7, f10
    r30 = r30 + 0x4;                          // addi r30, r30, 0x4
    f3 = f4;                                  // fmr f3, f4
    if (!(cr0 & 2))                           // bne+ .L_803BF794
        goto L_803BF794;
    r5 = r7;                                  // mr r5, r7
L_803BF794:
    f10 = sl_fp_madds(f4, f8, f10);           // fmadds f10, f4, f8, f10
    r9 = r5 << 2;                             // slwi r9, r5, 2
    if (--ctr == 0)                           // bdz .L_803BF844
        goto L_803BF844;
    r10 = *(uint32_t *)SL_EA(r31, r9);        // lwzx r10, r9, r31
    f10 = sl_fp_fctiwz(f10);                  // fctiwz f10, f10
    r10 = r10 ^ 0x80000000;                   // xoris r10, r10, 0x8000
    stack[0xc / 4] = r10;                     // stw r10, 0xc(r1)
    sl_fp_stfiwx(r30 + r26, f10);             // stfiwx f10, r26, r30
    f4 = sl_fp_from_words(stack[0x8 / 4], stack[0xc / 4]); // lfd f4, 0x8(r1)
    f4 = sl_fp_subs(f4, f9);                  // fsubs f4, f4, f9
    goto L_803BF744;                          // b .L_803BF744
L_803BF7C0:
    cr0 = (int32_t)r5 < (int32_t)r8 ? 8 : (int32_t)r5 > (int32_t)r8 ? 4 : 2; // cmpw r5, r8
    f6 = sl_fp_lfs(SL_EA(r10_p, 0x4));        // lfs f6, 0x4(r10)
    if (!(cr0 & 2))                           // bne+ .L_803BF7D0
        goto L_803BF7D0;
    r5 = r7;                                  // mr r5, r7
L_803BF7D0:
    r11 = r5 << 2;                            // slwi r11, r5, 2
    r5 = r5 + 0x1;                            // addi r5, r5, 0x1
    r29 = *(uint32_t *)SL_EA(r31, r11);       // lwzx r29, r11, r31
    f10 = sl_fp_muls(f1, f5);                 // fmuls f10, f1, f5
    cr0 = (int32_t)r5 < (int32_t)r8 ? 8 : (int32_t)r5 > (int32_t)r8 ? 4 : 2; // cmpw r5, r8
    r29 = r29 ^ 0x80000000;                   // xoris r29, r29, 0x8000
    f1 = f3;                                  // fmr f1, f3
    f7 = sl_fp_lfs(SL_EA(r10_p, 0x8));        // lfs f7, 0x8(r10)
    stack[0xc / 4] = r29;                     // stw r29, 0xc(r1)
    f10 = sl_fp_madds(f2, f6, f10);           // fmadds f10, f2, f6, f10
    f8 = sl_fp_lfs(SL_EA(r10_p, 0xc));        // lfs f8, 0xc(r10)
    f10 = sl_fp_madds(f3, f7, f10);           // fmadds f10, f3, f7, f10
    f3 = sl_fp_from_words(stack[0x8 / 4], stack[0xc / 4]); // lfd f3, 0x8(r1)
    f2 = f4;                                  // fmr f2, f4
    r30 = r30 + 0x4;                          // addi r30, r30, 0x4
    f3 = sl_fp_subs(f3, f9);                  // fsubs f3, f3, f9
    if (!(cr0 & 2))                           // bne+ .L_803BF818
        goto L_803BF818;
    r5 = r7;                                  // mr r5, r7
L_803BF818:
    f10 = sl_fp_madds(f4, f8, f10);           // fmadds f10, f4, f8, f10
    r9 = r5 << 2;                             // slwi r9, r5, 2
    if (--ctr == 0)                           // bdz .L_803BF844
        goto L_803BF844;
    r10 = *(uint32_t *)SL_EA(r31, r9);        // lwzx r10, r9, r31
    f10 = sl_fp_fctiwz(f10);                  // fctiwz f10, f10
    r10 = r10 ^ 0x80000000;                   // xoris r10, r10, 0x8000
    stack[0xc / 4] = r10;                     // stw r10, 0xc(r1)
    sl_fp_stfiwx(r30 + r26, f10);             // stfiwx f10, r26, r30
    f4 = sl_fp_from_words(stack[0x8 / 4], stack[0xc / 4]); // lfd f4, 0x8(r1)
    f4 = sl_fp_subs(f4, f9);                  // fsubs f4, f4, f9
    goto L_803BF744;                          // b .L_803BF744
L_803BF844:
    f10 = sl_fp_fctiwz(f10);                  // fctiwz f10, f10
    sl_fp_stfiwx(r30 + r26, f10);             // stfiwx f10, r26, r30
    r9_p = r3->old;                           // lwz r9, 0x8(r3)
    f1 = sl_fp_fctiwz(f1);                    // fctiwz f1, f1
    f2 = sl_fp_fctiwz(f2);                    // fctiwz f2, f2
    f3 = sl_fp_fctiwz(f3);                    // fctiwz f3, f3
    sl_fp_stfiwx(r9_p, f1);                   // stfiwx f1, r0, r9
    r10_p = SL_EA(r9_p, 0x4);                 // addi r10, r9, 0x4
    sl_fp_stfiwx(r10_p, f2);                  // stfiwx f2, r0, r10
    r10_p = SL_EA(r9_p, 0x8);                 // addi r10, r9, 0x8
    sl_fp_stfiwx(r10_p, f3);                  // stfiwx f3, r0, r10
    r3->posLo = r4;                           // stw r4, 0xc(r3)
    r3->posHi = r5;                           // stw r5, 0x10(r3)
}
