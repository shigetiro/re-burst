// sonar-override: psov3 .text:0x803BED6C portability
// The assembly line for line, onto the console's paired singles (sonarlib's porting model, Inline assembly). Two
// sample pairs a step; fctiw rounds to nearest, where MusyX's other conversions truncate.
#include <sonar/legacy/math.h>

void DoCrossTalk(void *a, void *b, f32 start, f32 end) {
    char *r3 = (char *)a;
    char *r4 = (char *)b;
    uint32_t r5, r6, r7, r8, r9, ctr;
    int32_t r10, r11;
    double f0;
    sl_ps f1 = sl_ps_fill(start), f2 = sl_ps_fill(end);
    sl_ps f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13, f14;
    uint32_t stack[0x28 / 4]; // the frame's words by offset, of which 0x8 to 0x27 are four doublewords

                                              // lis r5, i2fMagic@ha
    f0 = i2fMagic;                            // lfd f0, i2fMagic@l(r5)
    r5 = 0x43300000;                          // lis r5, 0x4330
    stack[0x8 / 4] = r5;                      // stw r5, 0x8(r1)
    stack[0x10 / 4] = r5;                     // stw r5, 0x10(r1)
    stack[0x18 / 4] = r5;                     // stw r5, 0x18(r1)
    stack[0x20 / 4] = r5;                     // stw r5, 0x20(r1)
    f3 = sl_ps_merge00(f2, f1);               // ps_merge00 f3, f2, f1
    f4 = sl_ps_merge00(f1, f2);               // ps_merge00 f4, f1, f2
                                              // lis r5, value0_6@ha
    f5 = sl_ps_fill(sl_fp_lfs(&value0_6));    // lfs f5, value0_6@l(r5)
    r5 = 0x4f;                                // li r5, 0x4f
    ctr = r5;                                 // mtctr r5
    r10 = -0x8;                               // li r10, -0x8
    r11 = -0x4;                               // li r11, -0x4
    f4 = sl_ps_muls0(f4, f5);                 // ps_muls0 f4, f4, f5
    r6 = *(uint32_t *)SL_PS_EA(r3, 0x0);      // lwz r6, 0x0(r3)
    r7 = *(uint32_t *)SL_PS_EA(r4, 0x0);      // lwz r7, 0x0(r4)
    r6 = r6 ^ 0x80000000;                     // xoris r6, r6, 0x8000
    r8 = *(uint32_t *)SL_PS_EA(r3, 0x4);      // lwz r8, 0x4(r3)
    r7 = r7 ^ 0x80000000;                     // xoris r7, r7, 0x8000
    r9 = *(uint32_t *)SL_PS_EA(r4, 0x4);      // lwz r9, 0x4(r4)
    r8 = r8 ^ 0x80000000;                     // xoris r8, r8, 0x8000
    stack[0xc / 4] = r6;                      // stw r6, 0xc(r1)
    r9 = r9 ^ 0x80000000;                     // xoris r9, r9, 0x8000
    stack[0x14 / 4] = r7;                     // stw r7, 0x14(r1)
    stack[0x1c / 4] = r8;                     // stw r8, 0x1c(r1)
    stack[0x24 / 4] = r9;                     // stw r9, 0x24(r1)
    f5.ps0 = sl_fp_from_words(stack[0x8 / 4], stack[0xc / 4]);   // lfd f5, 0x8(r1)
    f6.ps0 = sl_fp_from_words(stack[0x10 / 4], stack[0x14 / 4]); // lfd f6, 0x10(r1)
    f5 = sl_ps_fill(sl_fp_subs(f5.ps0, f0));  // fsubs f5, f5, f0
    f7.ps0 = sl_fp_from_words(stack[0x18 / 4], stack[0x1c / 4]); // lfd f7, 0x18(r1)
    f6 = sl_ps_fill(sl_fp_subs(f6.ps0, f0));  // fsubs f6, f6, f0
    f8.ps0 = sl_fp_from_words(stack[0x20 / 4], stack[0x24 / 4]); // lfd f8, 0x20(r1)
    f7 = sl_ps_fill(sl_fp_subs(f7.ps0, f0));  // fsubs f7, f7, f0
    f8 = sl_ps_fill(sl_fp_subs(f8.ps0, f0));  // fsubs f8, f8, f0
L_803BEE04:
    f9 = sl_ps_merge00(f5, f6);               // ps_merge00 f9, f5, f6
    r3 = r3 + 0x8;                            // lwzu r6, 0x8(r3)
    r6 = *(uint32_t *)SL_PS_EA(r3, 0x0);
    f10 = sl_ps_merge00(f7, f8);              // ps_merge00 f10, f7, f8
    r4 = r4 + 0x8;                            // lwzu r7, 0x8(r4)
    r7 = *(uint32_t *)SL_PS_EA(r4, 0x0);
    r6 = r6 ^ 0x80000000;                     // xoris r6, r6, 0x8000
    r8 = *(uint32_t *)SL_PS_EA(r3, 0x4);      // lwz r8, 0x4(r3)
    f11 = sl_ps_mul(f9, f3);                  // ps_mul f11, f9, f3
    r7 = r7 ^ 0x80000000;                     // xoris r7, r7, 0x8000
    f12 = sl_ps_mul(f9, f4);                  // ps_mul f12, f9, f4
    r9 = *(uint32_t *)SL_PS_EA(r4, 0x4);      // lwz r9, 0x4(r4)
    f13 = sl_ps_mul(f10, f3);                 // ps_mul f13, f10, f3
    r8 = r8 ^ 0x80000000;                     // xoris r8, r8, 0x8000
    f14 = sl_ps_mul(f10, f4);                 // ps_mul f14, f10, f4
    stack[0xc / 4] = r6;                      // stw r6, 0xc(r1)
    f11 = sl_ps_sum0(f11, f11, f11);          // ps_sum0 f11, f11, f11, f11
    r9 = r9 ^ 0x80000000;                     // xoris r9, r9, 0x8000
    f12 = sl_ps_sum0(f12, f12, f12);          // ps_sum0 f12, f12, f12, f12
    stack[0x14 / 4] = r7;                     // stw r7, 0x14(r1)
    f13 = sl_ps_sum0(f13, f13, f13);          // ps_sum0 f13, f13, f13, f13
    stack[0x1c / 4] = r8;                     // stw r8, 0x1c(r1)
    f14 = sl_ps_sum0(f14, f14, f14);          // ps_sum0 f14, f14, f14, f14
    stack[0x24 / 4] = r9;                     // stw r9, 0x24(r1)
    f11.ps0 = sl_fp_fctiw(f11.ps0);           // fctiw f11, f11
    f5.ps0 = sl_fp_from_words(stack[0x8 / 4], stack[0xc / 4]);   // lfd f5, 0x8(r1)
    f12.ps0 = sl_fp_fctiw(f12.ps0);           // fctiw f12, f12
    f6.ps0 = sl_fp_from_words(stack[0x10 / 4], stack[0x14 / 4]); // lfd f6, 0x10(r1)
    f13.ps0 = sl_fp_fctiw(f13.ps0);           // fctiw f13, f13
    f5 = sl_ps_fill(sl_fp_subs(f5.ps0, f0));  // fsubs f5, f5, f0
    f14.ps0 = sl_fp_fctiw(f14.ps0);           // fctiw f14, f14
    f7.ps0 = sl_fp_from_words(stack[0x18 / 4], stack[0x1c / 4]); // lfd f7, 0x18(r1)
    sl_fp_stfiwx(r3 + r10, f11.ps0);          // stfiwx f11, r10, r3
    f6 = sl_ps_fill(sl_fp_subs(f6.ps0, f0));  // fsubs f6, f6, f0
    sl_fp_stfiwx(r4 + r10, f12.ps0);          // stfiwx f12, r10, r4
    f8.ps0 = sl_fp_from_words(stack[0x20 / 4], stack[0x24 / 4]); // lfd f8, 0x20(r1)
    sl_fp_stfiwx(r3 + r11, f13.ps0);          // stfiwx f13, r11, r3
    f7 = sl_ps_fill(sl_fp_subs(f7.ps0, f0));  // fsubs f7, f7, f0
    sl_fp_stfiwx(r4 + r11, f14.ps0);          // stfiwx f14, r11, r4
    f8 = sl_ps_fill(sl_fp_subs(f8.ps0, f0));  // fsubs f8, f8, f0
    if (--ctr != 0)                           // bdnz .L_803BEE04
        goto L_803BEE04;
    f9 = sl_ps_merge00(f5, f6);               // ps_merge00 f9, f5, f6
    r3 = r3 + 0x8;                            // addi r3, r3, 0x8
    f10 = sl_ps_merge00(f7, f8);              // ps_merge00 f10, f7, f8
    r4 = r4 + 0x8;                            // addi r4, r4, 0x8
    f11 = sl_ps_mul(f9, f3);                  // ps_mul f11, f9, f3
    f12 = sl_ps_mul(f9, f4);                  // ps_mul f12, f9, f4
    f13 = sl_ps_mul(f10, f3);                 // ps_mul f13, f10, f3
    f14 = sl_ps_mul(f10, f4);                 // ps_mul f14, f10, f4
    f11 = sl_ps_sum0(f11, f11, f11);          // ps_sum0 f11, f11, f11, f11
    f12 = sl_ps_sum0(f12, f12, f12);          // ps_sum0 f12, f12, f12, f12
    f13 = sl_ps_sum0(f13, f13, f13);          // ps_sum0 f13, f13, f13, f13
    f14 = sl_ps_sum0(f14, f14, f14);          // ps_sum0 f14, f14, f14, f14
    f11.ps0 = sl_fp_fctiw(f11.ps0);           // fctiw f11, f11
    f12.ps0 = sl_fp_fctiw(f12.ps0);           // fctiw f12, f12
    f13.ps0 = sl_fp_fctiw(f13.ps0);           // fctiw f13, f13
    f14.ps0 = sl_fp_fctiw(f14.ps0);           // fctiw f14, f14
    sl_fp_stfiwx(r3 + r10, f11.ps0);          // stfiwx f11, r10, r3
    sl_fp_stfiwx(r4 + r10, f12.ps0);          // stfiwx f12, r10, r4
    sl_fp_stfiwx(r3 + r11, f13.ps0);          // stfiwx f13, r11, r3
    sl_fp_stfiwx(r4 + r11, f14.ps0);          // stfiwx f14, r11, r4
}
