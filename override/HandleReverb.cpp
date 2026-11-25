// sonar-override: psov3 .text:0x803BEEFC portability
// The assembly line for line (sonarlib's porting model, Inline assembly). SoundReverb holds pointers, so its fields are
// read by name. The console's bug kept: the predelay's position is stored to 0x1b8(r30), into the predelay buffer, not
// to 0x1b8(r28), its preDelayCurrent[k], which never moves, so the predelay is one sample long.
#include <sonar/legacy/math.h>

void HandleReverb(void *sptr, void *rv, int k) {
    char *r3 = (char *)sptr;
    SoundReverb *r4 = (SoundReverb *)rv;
    int32_t r5 = k;
    // A register that holds an integer and pointers in turn is a local for each: _p a pointer to samples, _d to delay
    // lines, and _<d> the field that the displacement d from it reaches.
    int32_t r7, r8, r9, r10, r11, r12, r14, r15, r16, r17, r18, r19, r20, r21, r22, r23, r24, r25, r28, r29, r30, r31;
    f32 *r4_p, *r5_p, *r6, *r26, *r29_p, *r30_p, *r31_p, *r31_16c, *r31_190;
    f32 **r28_1ac, **r28_1b8;
    SoundReverbDelay *r27, *r29_d;
    double f2, f3, f4, f5, f6, f8, f9, f10, f12, f13, f14, f15, f16, f17, f18, f19, f20, f21, f22, f23, f24, f25;
    uint32_t cr0, cr1, cr5, cr6, cr7, ctr; // a cr field as its four bits: LT 8, GT 4, EQ 2, SO 1
    uint32_t stack[0x60 / 4]; // the frame's words by offset: r5 at 0x50, a doubleword at 0x58
    SoundReverb *stack_54;    // r4, at 0x54

    stack[0x50 / 4] = r5;                     // stw r5, 0x50(r1)
    stack_54 = r4;                            // stw r4, 0x54(r1)
                                              // lis r31, value0_3@ha
    f6 = sl_fp_lfs(&value0_3);                // lfs f6, value0_3@l(r31)
                                              // lis r31, value0_6@ha
    f9 = sl_fp_lfs(&value0_6);                // lfs f9, value0_6@l(r31)
                                              // lis r31, i2fMagic@ha
    f5 = i2fMagic;                            // lfd f5, i2fMagic@l(r31)
    f2 = sl_fp_lfs(&r4->coloration);          // lfs f2, 0x168(r4)
    f15 = sl_fp_lfs(&r4->damping);            // lfs f15, 0x1a0(r4)
    f8 = sl_fp_lfs(&r4->mix);                 // lfs f8, 0x19c(r4)
    f3 = sl_fp_muls(f8, f9);                  // fmuls f3, f8, f9
    f4 = sl_fp_subs(f9, f3);                  // fsubs f4, f9, f3
    r30 = r5 << 1;                            // slwi r30, r5, 1
    r30 = r30 + r5;                           // add r30, r30, r5
    r31 = r30 * 0x14;                         // mulli r31, r30, 0x14
    r29_d = &r4->comb[0];                     // addi r29, r4, 0xb4
    r29_d = r29_d + r31 / 0x14;               // add r29, r29, r31: r30 delay lines of 0x14 bytes
    r27 = &r4->allPass[0];                    // addi r27, r4, 0x0
    r27 = r27 + r31 / 0x14;                   // add r27, r27, r31
    r31 = r30 << 2;                           // slwi r31, r30, 2
    r31_16c = &r4->feedback[r31 / 4];         // add r31, r31, r4
    f22 = sl_fp_lfs(&r31_16c[0]);             // lfs f22, 0x16c(r31)
    f23 = sl_fp_lfs(&r31_16c[1]);             // lfs f23, 0x170(r31)
    f24 = sl_fp_lfs(&r31_16c[2]);             // lfs f24, 0x174(r31)
    r31 = r5 << 2;                            // slwi r31, r5, 2
    r31_190 = &r4->lowPassLast[r31 / 4];      // add r31, r31, r4
    f25 = sl_fp_lfs(r31_190);                 // lfs f25, 0x190(r31)
    r31 = r4->preDelayFrames;                 // lwz r31, 0x1a4(r4)
    r30 = 0x43300000;                         // lis r30, 0x4330
    stack[0x58 / 4] = r30;                    // stw r30, 0x58(r1)
    r22 = r31 - 0x1;                          // subi r22, r31, 0x1
    r22 = r22 << 2;                           // slwi r22, r22, 2
    r28 = r5 << 2;                            // slwi r28, r5, 2
    r28_1ac = &r4->preDelay[r28 / 4];         // add r28, r28, r4
    r28_1b8 = &r4->preDelayCurrent[r28 / 4];
    cr7 = r31 < 0 ? 8 : r31 > 0 ? 4 : 2;      // cmpwi cr7, r31, 0x0
    r21 = r29_d[0].writeOffset;               // lwz r21, 0x0(r29)
    r20 = r29_d[0].readOffset;                // lwz r20, 0x4(r29)
    r19 = r29_d[1].writeOffset;               // lwz r19, 0x14(r29)
    r18 = r29_d[1].readOffset;                // lwz r18, 0x18(r29)
    r17 = r29_d[2].writeOffset;               // lwz r17, 0x28(r29)
    r16 = r29_d[2].readOffset;                // lwz r16, 0x2c(r29)
    f16 = sl_fp_lfs(&r29_d[0].last);          // lfs f16, 0x10(r29)
    f17 = sl_fp_lfs(&r29_d[1].last);          // lfs f17, 0x24(r29)
    f18 = sl_fp_lfs(&r29_d[2].last);          // lfs f18, 0x38(r29)
    r25 = r29_d[0].byteLength;                // lwz r25, 0x8(r29)
    r24 = r29_d[1].byteLength;                // lwz r24, 0x1c(r29)
    r23 = r29_d[2].byteLength;                // lwz r23, 0x30(r29)
    r4_p = r29_d[0].samples;                  // lwz r4, 0xc(r29)
    r5_p = r29_d[1].samples;                  // lwz r5, 0x20(r29)
    r6 = r29_d[2].samples;                    // lwz r6, 0x34(r29)
    r12 = r27[0].writeOffset;                 // lwz r12, 0x0(r27)
    r11 = r27[0].readOffset;                  // lwz r11, 0x4(r27)
    r10 = r27[1].writeOffset;                 // lwz r10, 0x14(r27)
    r9 = r27[1].readOffset;                   // lwz r9, 0x18(r27)
    r8 = r27[2].writeOffset;                  // lwz r8, 0x28(r27)
    r7 = r27[2].readOffset;                   // lwz r7, 0x2c(r27)
    f19 = sl_fp_lfs(&r27[0].last);            // lfs f19, 0x10(r27)
    f20 = sl_fp_lfs(&r27[1].last);            // lfs f20, 0x24(r27)
    f21 = sl_fp_lfs(&r27[2].last);            // lfs f21, 0x38(r27)
    r15 = r27[0].byteLength;                  // lwz r15, 0x8(r27)
    r14 = r27[1].byteLength;                  // lwz r14, 0x1c(r27)
    r30 = *(uint32_t *)SL_PS_EA(r3, 0x0);     // lwz r30, 0x0(r3)
    r30 = r30 ^ 0x80000000;                   // xoris r30, r30, 0x8000
    stack[0x5c / 4] = r30;                    // stw r30, 0x5c(r1)
    f12 = sl_fp_from_words(stack[0x58 / 4], stack[0x5c / 4]); // lfd f12, 0x58(r1)
    f12 = sl_fp_subs(f12, f5);                // fsubs f12, f12, f5
    r31 = 0x9f;                               // li r31, 0x9f
    ctr = r31;                                // mtctr r31
L_803BF048:
    f13 = f12;                                // fmr f13, f12
    if (cr7 & 2)                              // beq cr7, .L_803BF078
        goto L_803BF078;
    r30_p = *r28_1ac;                         // lwz r30, 0x1ac(r28)
    r29_p = *r28_1b8;                         // lwz r29, 0x1b8(r28)
    r31_p = SL_PS_EA(r30_p, r22);             // add r31, r22, r30
    r29_p = SL_PS_EA(r29_p, 0x4);             // addi r29, r29, 0x4
    f13 = sl_fp_lfs(SL_PS_EA(r29_p, -0x4));   // lfs f13, -0x4(r29)
    cr0 = r29_p < r31_p ? 8 : r29_p > r31_p ? 4 : 2; // cmpw r29, r31
    sl_fp_stfs(SL_PS_EA(r29_p, -0x4), f12);   // stfs f12, -0x4(r29)
    if (!(cr0 & 2))                           // bne+ .L_803BF074
        goto L_803BF074;
    r29_p = r30_p;                            // mr r29, r30
L_803BF074:
    *(uint32_t *)SL_PS_EA(r30_p, 0x1b8) = (uint32_t)(uintptr_t)r29_p; // stw r29, 0x1b8(r30): the address's low word
L_803BF078:
    f8 = sl_fp_madds(f22, f16, f13);          // fmadds f8, f22, f16, f13
    r3 = r3 + 0x4;                            // lwzu r29, 0x4(r3)
    r29 = *(uint32_t *)SL_PS_EA(r3, 0x0);
    f9 = sl_fp_madds(f23, f17, f13);          // fmadds f9, f23, f17, f13
    sl_fp_stfs(SL_PS_EA(r4_p, r21), f8);      // stfsx f8, r4, r21
    r21 = r21 + 0x4;                          // addi r21, r21, 0x4
    sl_fp_stfs(SL_PS_EA(r5_p, r19), f9);      // stfsx f9, r5, r19
    f14 = sl_fp_lfs(SL_PS_EA(r4_p, r20));     // lfsx f14, r4, r20
    r20 = r20 + 0x4;                          // addi r20, r20, 0x4
    f17 = sl_fp_lfs(SL_PS_EA(r5_p, r18));     // lfsx f17, r5, r18
    cr0 = r21 < r25 ? 8 : r21 > r25 ? 4 : 2;  // cmpw r21, r25
    cr1 = r20 < r25 ? 8 : r20 > r25 ? 4 : 2;  // cmpw cr1, r20, r25
    r19 = r19 + 0x4;                          // addi r19, r19, 0x4
    r18 = r18 + 0x4;                          // addi r18, r18, 0x4
    f16 = f14;                                // fmr f16, f14
    cr5 = r19 < r24 ? 8 : r19 > r24 ? 4 : 2;  // cmpw cr5, r19, r24
    f14 = sl_fp_adds(f14, f17);               // fadds f14, f14, f17
    cr6 = r18 < r24 ? 8 : r18 > r24 ? 4 : 2;  // cmpw cr6, r18, r24
    if (!(cr0 & 2))                           // bne+ .L_803BF0C4
        goto L_803BF0C4;
    r21 = 0x0;                                // li r21, 0x0
L_803BF0C4:
    f8 = sl_fp_madds(f24, f18, f13);          // fmadds f8, f24, f18, f13
    if (!(cr1 & 2))                           // bne+ cr1, .L_803BF0D0
        goto L_803BF0D0;
    r20 = 0x0;                                // li r20, 0x0
L_803BF0D0:
    sl_fp_stfs(SL_PS_EA(r6, r17), f8);        // stfsx f8, r6, r17
    r17 = r17 + 0x4;                          // addi r17, r17, 0x4
    if (!(cr5 & 2))                           // bne+ cr5, .L_803BF0E0
        goto L_803BF0E0;
    r19 = 0x0;                                // li r19, 0x0
L_803BF0E0:
    f18 = sl_fp_lfs(SL_PS_EA(r6, r16));       // lfsx f18, r6, r16
    r16 = r16 + 0x4;                          // addi r16, r16, 0x4
    cr0 = r17 < r23 ? 8 : r17 > r23 ? 4 : 2;  // cmpw r17, r23
    if (!(cr6 & 2))                           // bne+ cr6, .L_803BF0F4
        goto L_803BF0F4;
    r18 = 0x0;                                // li r18, 0x0
L_803BF0F4:
    f14 = sl_fp_adds(f14, f18);               // fadds f14, f14, f18
    cr1 = r16 < r23 ? 8 : r16 > r23 ? 4 : 2;  // cmpw cr1, r16, r23
    r26 = r27[0].samples;                     // lwz r26, 0xc(r27)
    f9 = sl_fp_madds(f2, f19, f14);           // fmadds f9, f2, f19, f14
    if (!(cr0 & 2))                           // bne+ .L_803BF10C
        goto L_803BF10C;
    r17 = 0x0;                                // li r17, 0x0
L_803BF10C:
    if (!(cr1 & 2))                           // bne+ cr1, .L_803BF114
        goto L_803BF114;
    r16 = 0x0;                                // li r16, 0x0
L_803BF114:
    r29 = r29 ^ 0x80000000;                   // xoris r29, r29, 0x8000
    sl_fp_stfs(SL_PS_EA(r26, r12), f9);       // stfsx f9, r26, r12
    f14 = sl_fp_nmsubs(f2, f9, f19);          // fnmsubs f14, f2, f9, f19
    r12 = r12 + 0x4;                          // addi r12, r12, 0x4
    f19 = sl_fp_lfs(SL_PS_EA(r26, r11));      // lfsx f19, r26, r11
    cr5 = r12 < r15 ? 8 : r12 > r15 ? 4 : 2;  // cmpw cr5, r12, r15
    r11 = r11 + 0x4;                          // addi r11, r11, 0x4
    r26 = r27[1].samples;                     // lwz r26, 0x20(r27)
    cr6 = r11 < r15 ? 8 : r11 > r15 ? 4 : 2;  // cmpw cr6, r11, r15
    f8 = sl_fp_madds(f2, f20, f14);           // fmadds f8, f2, f20, f14
    if (!(cr5 & 2))                           // bne+ cr5, .L_803BF144
        goto L_803BF144;
    r12 = 0x0;                                // li r12, 0x0
L_803BF144:
    stack[0x5c / 4] = r29;                    // stw r29, 0x5c(r1)
    sl_fp_stfs(SL_PS_EA(r26, r10), f8);       // stfsx f8, r26, r10
    f14 = sl_fp_nmsubs(f2, f8, f20);          // fnmsubs f14, f2, f8, f20
    r10 = r10 + 0x4;                          // addi r10, r10, 0x4
    if (!(cr6 & 2))                           // bne+ cr6, .L_803BF15C
        goto L_803BF15C;
    r11 = 0x0;                                // li r11, 0x0
L_803BF15C:
    f20 = sl_fp_lfs(SL_PS_EA(r26, r9));       // lfsx f20, r26, r9
    cr0 = r10 < r14 ? 8 : r10 > r14 ? 4 : 2;  // cmpw r10, r14
    f14 = sl_fp_muls(f14, f6);                // fmuls f14, f14, f6
    r9 = r9 + 0x4;                            // addi r9, r9, 0x4
    cr1 = r9 < r14 ? 8 : r9 > r14 ? 4 : 2;    // cmpw cr1, r9, r14
    f10 = sl_fp_from_words(stack[0x58 / 4], stack[0x5c / 4]); // lfd f10, 0x58(r1)
    f14 = sl_fp_madds(f15, f25, f14);         // fmadds f14, f15, f25, f14
    if (!(cr0 & 2))                           // bne+ .L_803BF180
        goto L_803BF180;
    r10 = 0x0;                                // li r10, 0x0
L_803BF180:
    r26 = r27[2].samples;                     // lwz r26, 0x34(r27)
    f9 = sl_fp_madds(f2, f21, f14);           // fmadds f9, f2, f21, f14
    f25 = f14;                                // fmr f25, f14
    if (!(cr1 & 2))                           // bne+ cr1, .L_803BF194
        goto L_803BF194;
    r9 = 0x0;                                 // li r9, 0x0
L_803BF194:
    sl_fp_stfs(SL_PS_EA(r26, r8), f9);        // stfsx f9, r26, r8
    f14 = sl_fp_nmsubs(f2, f9, f21);          // fnmsubs f14, f2, f9, f21
    r31 = r27[2].byteLength;                  // lwz r31, 0x30(r27)
    f8 = sl_fp_muls(f4, f12);                 // fmuls f8, f4, f12
    f21 = sl_fp_lfs(SL_PS_EA(r26, r7));       // lfsx f21, r26, r7
    r8 = r8 + 0x4;                            // addi r8, r8, 0x4
    r7 = r7 + 0x4;                            // addi r7, r7, 0x4
    f14 = sl_fp_madds(f3, f14, f8);           // fmadds f14, f3, f14, f8
    cr5 = r8 < r31 ? 8 : r8 > r31 ? 4 : 2;    // cmpw cr5, r8, r31
    cr6 = r7 < r31 ? 8 : r7 > r31 ? 4 : 2;    // cmpw cr6, r7, r31
    f14 = sl_fp_fctiwz(f14);                  // fctiwz f14, f14
    if (!(cr5 & 2))                           // bne+ cr5, .L_803BF1C8
        goto L_803BF1C8;
    r8 = 0x0;                                 // li r8, 0x0
L_803BF1C8:
    if (!(cr6 & 2))                           // bne+ cr6, .L_803BF1D0
        goto L_803BF1D0;
    r7 = 0x0;                                 // li r7, 0x0
L_803BF1D0:
    r31 = -0x4;                               // li r31, -0x4
    f12 = sl_fp_subs(f10, f5);                // fsubs f12, f10, f5
    sl_fp_stfiwx(r3 + r31, f14);              // stfiwx f14, r3, r31
    if (--ctr != 0)                           // bdnz .L_803BF048
        goto L_803BF048;
    f13 = f12;                                // fmr f13, f12
    if (cr7 & 2)                              // beq cr7, .L_803BF210
        goto L_803BF210;
    r30_p = *r28_1ac;                         // lwz r30, 0x1ac(r28)
    r29_p = *r28_1b8;                         // lwz r29, 0x1b8(r28)
    r31_p = SL_PS_EA(r30_p, r22);             // add r31, r22, r30
    r29_p = SL_PS_EA(r29_p, 0x4);             // addi r29, r29, 0x4
    f13 = sl_fp_lfs(SL_PS_EA(r29_p, -0x4));   // lfs f13, -0x4(r29)
    cr0 = r29_p < r31_p ? 8 : r29_p > r31_p ? 4 : 2; // cmpw r29, r31
    sl_fp_stfs(SL_PS_EA(r29_p, -0x4), f12);   // stfs f12, -0x4(r29)
    if (!(cr0 & 2))                           // bne+ .L_803BF20C
        goto L_803BF20C;
    r29_p = r30_p;                            // mr r29, r30
L_803BF20C:
    *(uint32_t *)SL_PS_EA(r30_p, 0x1b8) = (uint32_t)(uintptr_t)r29_p; // stw r29, 0x1b8(r30): the address's low word
L_803BF210:
    f8 = sl_fp_madds(f22, f16, f13);          // fmadds f8, f22, f16, f13
    f9 = sl_fp_madds(f23, f17, f13);          // fmadds f9, f23, f17, f13
    sl_fp_stfs(SL_PS_EA(r4_p, r21), f8);      // stfsx f8, r4, r21
    r21 = r21 + 0x4;                          // addi r21, r21, 0x4
    sl_fp_stfs(SL_PS_EA(r5_p, r19), f9);      // stfsx f9, r5, r19
    f14 = sl_fp_lfs(SL_PS_EA(r4_p, r20));     // lfsx f14, r4, r20
    r20 = r20 + 0x4;                          // addi r20, r20, 0x4
    f17 = sl_fp_lfs(SL_PS_EA(r5_p, r18));     // lfsx f17, r5, r18
    cr0 = r21 < r25 ? 8 : r21 > r25 ? 4 : 2;  // cmpw r21, r25
    cr1 = r20 < r25 ? 8 : r20 > r25 ? 4 : 2;  // cmpw cr1, r20, r25
    r19 = r19 + 0x4;                          // addi r19, r19, 0x4
    r18 = r18 + 0x4;                          // addi r18, r18, 0x4
    f16 = f14;                                // fmr f16, f14
    cr5 = r19 < r24 ? 8 : r19 > r24 ? 4 : 2;  // cmpw cr5, r19, r24
    f14 = sl_fp_adds(f14, f17);               // fadds f14, f14, f17
    cr6 = r18 < r24 ? 8 : r18 > r24 ? 4 : 2;  // cmpw cr6, r18, r24
    if (!(cr0 & 2))                           // bne+ .L_803BF258
        goto L_803BF258;
    r21 = 0x0;                                // li r21, 0x0
L_803BF258:
    f8 = sl_fp_madds(f24, f18, f13);          // fmadds f8, f24, f18, f13
    if (!(cr1 & 2))                           // bne+ cr1, .L_803BF264
        goto L_803BF264;
    r20 = 0x0;                                // li r20, 0x0
L_803BF264:
    sl_fp_stfs(SL_PS_EA(r6, r17), f8);        // stfsx f8, r6, r17
    r17 = r17 + 0x4;                          // addi r17, r17, 0x4
    if (!(cr5 & 2))                           // bne+ cr5, .L_803BF274
        goto L_803BF274;
    r19 = 0x0;                                // li r19, 0x0
L_803BF274:
    f18 = sl_fp_lfs(SL_PS_EA(r6, r16));       // lfsx f18, r6, r16
    r16 = r16 + 0x4;                          // addi r16, r16, 0x4
    cr0 = r17 < r23 ? 8 : r17 > r23 ? 4 : 2;  // cmpw r17, r23
    if (!(cr6 & 2))                           // bne+ cr6, .L_803BF288
        goto L_803BF288;
    r18 = 0x0;                                // li r18, 0x0
L_803BF288:
    f14 = sl_fp_adds(f14, f18);               // fadds f14, f14, f18
    cr1 = r16 < r23 ? 8 : r16 > r23 ? 4 : 2;  // cmpw cr1, r16, r23
    r26 = r27[0].samples;                     // lwz r26, 0xc(r27)
    f9 = sl_fp_madds(f2, f19, f14);           // fmadds f9, f2, f19, f14
    if (!(cr0 & 2))                           // bne+ .L_803BF2A0
        goto L_803BF2A0;
    r17 = 0x0;                                // li r17, 0x0
L_803BF2A0:
    if (!(cr1 & 2))                           // bne+ cr1, .L_803BF2A8
        goto L_803BF2A8;
    r16 = 0x0;                                // li r16, 0x0
L_803BF2A8:
    sl_fp_stfs(SL_PS_EA(r26, r12), f9);       // stfsx f9, r26, r12
    f14 = sl_fp_nmsubs(f2, f9, f19);          // fnmsubs f14, f2, f9, f19
    r12 = r12 + 0x4;                          // addi r12, r12, 0x4
    f19 = sl_fp_lfs(SL_PS_EA(r26, r11));      // lfsx f19, r26, r11
    cr5 = r12 < r15 ? 8 : r12 > r15 ? 4 : 2;  // cmpw cr5, r12, r15
    r11 = r11 + 0x4;                          // addi r11, r11, 0x4
    r26 = r27[1].samples;                     // lwz r26, 0x20(r27)
    cr6 = r11 < r15 ? 8 : r11 > r15 ? 4 : 2;  // cmpw cr6, r11, r15
    f8 = sl_fp_madds(f2, f20, f14);           // fmadds f8, f2, f20, f14
    if (!(cr5 & 2))                           // bne+ cr5, .L_803BF2D4
        goto L_803BF2D4;
    r12 = 0x0;                                // li r12, 0x0
L_803BF2D4:
    sl_fp_stfs(SL_PS_EA(r26, r10), f8);       // stfsx f8, r26, r10
    f14 = sl_fp_nmsubs(f2, f8, f20);          // fnmsubs f14, f2, f8, f20
    r10 = r10 + 0x4;                          // addi r10, r10, 0x4
    if (!(cr6 & 2))                           // bne+ cr6, .L_803BF2E8
        goto L_803BF2E8;
    r11 = 0x0;                                // li r11, 0x0
L_803BF2E8:
    f20 = sl_fp_lfs(SL_PS_EA(r26, r9));       // lfsx f20, r26, r9
    cr0 = r10 < r14 ? 8 : r10 > r14 ? 4 : 2;  // cmpw r10, r14
    f14 = sl_fp_muls(f14, f6);                // fmuls f14, f14, f6
    r9 = r9 + 0x4;                            // addi r9, r9, 0x4
    cr1 = r9 < r14 ? 8 : r9 > r14 ? 4 : 2;    // cmpw cr1, r9, r14
    f14 = sl_fp_madds(f15, f25, f14);         // fmadds f14, f15, f25, f14
    if (!(cr0 & 2))                           // bne+ .L_803BF308
        goto L_803BF308;
    r10 = 0x0;                                // li r10, 0x0
L_803BF308:
    r26 = r27[2].samples;                     // lwz r26, 0x34(r27)
    r5 = stack[0x50 / 4];                     // lwz r5, 0x50(r1)
    r4 = stack_54;                            // lwz r4, 0x54(r1)
    f9 = sl_fp_madds(f2, f21, f14);           // fmadds f9, f2, f21, f14
    f25 = f14;                                // fmr f25, f14
    if (!(cr1 & 2))                           // bne+ cr1, .L_803BF324
        goto L_803BF324;
    r9 = 0x0;                                 // li r9, 0x0
L_803BF324:
    sl_fp_stfs(SL_PS_EA(r26, r8), f9);        // stfsx f9, r26, r8
    f14 = sl_fp_nmsubs(f2, f9, f21);          // fnmsubs f14, f2, f9, f21
    r29 = r27[2].byteLength;                  // lwz r29, 0x30(r27)
    f8 = sl_fp_muls(f4, f12);                 // fmuls f8, f4, f12
    f21 = sl_fp_lfs(SL_PS_EA(r26, r7));       // lfsx f21, r26, r7
    r8 = r8 + 0x4;                            // addi r8, r8, 0x4
    r7 = r7 + 0x4;                            // addi r7, r7, 0x4
    f14 = sl_fp_madds(f3, f14, f8);           // fmadds f14, f3, f14, f8
    cr5 = r8 < r29 ? 8 : r8 > r29 ? 4 : 2;    // cmpw cr5, r8, r29
    cr6 = r7 < r29 ? 8 : r7 > r29 ? 4 : 2;    // cmpw cr6, r7, r29
    f14 = sl_fp_fctiwz(f14);                  // fctiwz f14, f14
    if (!(cr5 & 2))                           // bne+ cr5, .L_803BF358
        goto L_803BF358;
    r8 = 0x0;                                 // li r8, 0x0
L_803BF358:
    if (!(cr6 & 2))                           // bne+ cr6, .L_803BF360
        goto L_803BF360;
    r7 = 0x0;                                 // li r7, 0x0
L_803BF360:
    r30 = r5 << 1;                            // slwi r30, r5, 1
    r30 = r30 + r5;                           // add r30, r30, r5
    r31 = r30 * 0x14;                         // mulli r31, r30, 0x14
    sl_fp_stfiwx(r3, f14);                    // stfiwx f14, r0, r3
    r29_d = &r4->comb[0];                     // addi r29, r4, 0xb4
    r29_d = r29_d + r31 / 0x14;               // add r29, r29, r31
    r29_d[0].writeOffset = r21;               // stw r21, 0x0(r29)
    r29_d[0].readOffset = r20;                // stw r20, 0x4(r29)
    r29_d[1].writeOffset = r19;               // stw r19, 0x14(r29)
    r29_d[1].readOffset = r18;                // stw r18, 0x18(r29)
    r29_d[2].writeOffset = r17;               // stw r17, 0x28(r29)
    r29_d[2].readOffset = r16;                // stw r16, 0x2c(r29)
    sl_fp_stfs(&r29_d[0].last, f16);          // stfs f16, 0x10(r29)
    sl_fp_stfs(&r29_d[1].last, f17);          // stfs f17, 0x24(r29)
    sl_fp_stfs(&r29_d[2].last, f18);          // stfs f18, 0x38(r29)
    r27[0].writeOffset = r12;                 // stw r12, 0x0(r27)
    r27[0].readOffset = r11;                  // stw r11, 0x4(r27)
    r27[1].writeOffset = r10;                 // stw r10, 0x14(r27)
    r27[1].readOffset = r9;                   // stw r9, 0x18(r27)
    r27[2].writeOffset = r8;                  // stw r8, 0x28(r27)
    r27[2].readOffset = r7;                   // stw r7, 0x2c(r27)
    sl_fp_stfs(&r27[0].last, f19);            // stfs f19, 0x10(r27)
    sl_fp_stfs(&r27[1].last, f20);            // stfs f20, 0x24(r27)
    sl_fp_stfs(&r27[2].last, f21);            // stfs f21, 0x38(r27)
    r31 = r5 << 2;                            // slwi r31, r5, 2
    r31_190 = &r4->lowPassLast[r31 / 4];      // add r31, r31, r4
    sl_fp_stfs(r31_190, f25);                 // stfs f25, 0x190(r31)
}
