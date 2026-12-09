// sonar-override: psov3 .text:0x803D99F8 portability
// The assembly line for line, onto the console's paired singles (sonarlib's porting model, Inline assembly). cr0 keeps
// zxy's test across the three blocks, which pick the order; fneg writes ps0 alone, so f10's ps1 keeps the sine.
#include <sonar/legacy/math.h>

#if defined(__DREAMCAST__)
extern void preburst_dc_fsca(s32 angle, f32 *s_out, f32 *c_out);
static inline void dc_fsca_ps(s32 angle, sl_ps *sin_out, sl_ps *cos_out) {
    f32 s, c;
    preburst_dc_fsca(angle, &s, &c);
    *sin_out = sl_ps_fill(s);
    *cos_out = sl_ps_fill(c);
}
#endif

void rotate_matrix_by_node_angles(const s32 *ang, u32 zxy) {
    const s32 *r3 = ang;
    u32 r4 = zxy;
    void *r5;
    void *r6;
    uaddr r7; // an angle's table offset, then its entry's address
    BOOL cr0, cr1; // the compares' eq bits, the only ones the branches test
    sl_ps f0, f1, f2, f3, f4, f5, f8, f9, f10, f11, f12;

#if defined(__DREAMCAST__)
    (void)r6;
#else
                                                 // lis r6, sin_cos_table@ha
    r6 = &sin_cos_table;                         // addi r6, r6, sin_cos_table@l
    r6 = *(SinCosPair **)r6;                     // lwz r6, 0x0(r6)
#endif
                                                 // lis r5, current_matrix@ha
    r5 = (saddr *)&current_matrix; // addi r5, r5, current_matrix@l
    r5 = (void *)*(uaddr *)r5;                   // lwz r5, 0x0(r5)
    f0 = sl_ps_load(SL_PS_EA(r5, 0x0));          // psq_l f0, 0x0(r5), 0, qr0
    f1 = sl_ps_load1(SL_PS_EA(r5, 0x8));         // psq_l f1, 0x8(r5), 1, qr0
    f2 = sl_ps_load(SL_PS_EA(r5, 0x10));         // psq_l f2, 0x10(r5), 0, qr0
    f3 = sl_ps_load1(SL_PS_EA(r5, 0x18));        // psq_l f3, 0x18(r5), 1, qr0
    f4 = sl_ps_load(SL_PS_EA(r5, 0x20));         // psq_l f4, 0x20(r5), 0, qr0
    f5 = sl_ps_load1(SL_PS_EA(r5, 0x28));        // psq_l f5, 0x28(r5), 1, qr0
    cr0 = (s32)r4 == 0;                          // cmpwi r4, 0x0
    if (!cr0) goto L_803D9A74;                   // bne .L_803D9A74
L_803D9A30:
    r7 = (u32)r3[2];                             // lwz r7, 0x8(r3)
#if defined(__DREAMCAST__)
    if ((r7 & 0xFFFFu) == 0u) goto L_803D9A70;
    dc_fsca_ps((s32)r7, &f10, &f11);
#else
    r7 = sl_int_rlwinm((u32)r7, 3, 13, 28);      // clrlslwi r7, r7, 16, 3
    cr1 = (s32)r7 == 0;                          // cmpwi cr1, r7, 0x0
    if (cr1) goto L_803D9A70;                    // beq cr1, .L_803D9A70
    r7 = (uaddr)r6 + r7;                         // add r7, r6, r7
    f10 = sl_ps_fill(sl_fp_lfs(SL_PS_EA(r7, 0x0))); // lfs f10, 0x0(r7)
    f11 = sl_ps_fill(sl_fp_lfs(SL_PS_EA(r7, 0x4))); // lfs f11, 0x4(r7)
#endif
    f9 = sl_ps_merge00(f10, f11);                // ps_merge00 f9, f10, f11
    f10.ps0 = -f10.ps0;                          // fneg f10, f10
    f8 = sl_ps_merge00(f11, f10);                // ps_merge00 f8, f11, f10
    f10 = sl_ps_muls0(f8, f0);                   // ps_muls0 f10, f8, f0
    f0 = sl_ps_madds1(f9, f0, f10);              // ps_madds1 f0, f9, f0, f10
    f11 = sl_ps_muls0(f8, f2);                   // ps_muls0 f11, f8, f2
    f2 = sl_ps_madds1(f9, f2, f11);              // ps_madds1 f2, f9, f2, f11
    f12 = sl_ps_muls0(f8, f4);                   // ps_muls0 f12, f8, f4
    f4 = sl_ps_madds1(f9, f4, f12);              // ps_madds1 f4, f9, f4, f12
L_803D9A70:
    if (!cr0) goto L_803D9B10;                   // bne .L_803D9B10
L_803D9A74:
    r7 = (u32)r3[1];                             // lwz r7, 0x4(r3)
#if defined(__DREAMCAST__)
    if ((r7 & 0xFFFFu) == 0u) goto L_803D9AC0;
    dc_fsca_ps((s32)r7, &f10, &f11);
#else
    r7 = sl_int_rlwinm((u32)r7, 3, 13, 28);      // clrlslwi r7, r7, 16, 3
    cr1 = (s32)r7 == 0;                          // cmpwi cr1, r7, 0x0
    if (cr1) goto L_803D9AC0;                    // beq cr1, .L_803D9AC0
    r7 = (uaddr)r6 + r7;                         // add r7, r6, r7
    f10 = sl_ps_fill(sl_fp_lfs(SL_PS_EA(r7, 0x0))); // lfs f10, 0x0(r7)
    f11 = sl_ps_fill(sl_fp_lfs(SL_PS_EA(r7, 0x4))); // lfs f11, 0x4(r7)
#endif
    f8 = sl_ps_merge00(f10, f11);                // ps_merge00 f8, f10, f11
    f10.ps0 = -f10.ps0;                          // fneg f10, f10
    f9 = sl_ps_merge00(f11, f10);                // ps_merge00 f9, f11, f10
    f10 = sl_ps_muls0(f8, f0);                   // ps_muls0 f10, f8, f0
    f1 = sl_ps_madds0(f9, f1, f10);              // ps_madds0 f1, f9, f1, f10
    f0 = sl_ps_merge11(f1, f0);                  // ps_merge11 f0, f1, f0
    f11 = sl_ps_muls0(f8, f2);                   // ps_muls0 f11, f8, f2
    f3 = sl_ps_madds0(f9, f3, f11);              // ps_madds0 f3, f9, f3, f11
    f2 = sl_ps_merge11(f3, f2);                  // ps_merge11 f2, f3, f2
    f12 = sl_ps_muls0(f8, f4);                   // ps_muls0 f12, f8, f4
    f5 = sl_ps_madds0(f9, f5, f12);              // ps_madds0 f5, f9, f5, f12
    f4 = sl_ps_merge11(f5, f4);                  // ps_merge11 f4, f5, f4
L_803D9AC0:
    r7 = (u32)r3[0];                             // lwz r7, 0x0(r3)
#if defined(__DREAMCAST__)
    if ((r7 & 0xFFFFu) == 0u) goto L_803D9B0C;
    dc_fsca_ps((s32)r7, &f10, &f11);
    (void)cr1;
#else
    r7 = sl_int_rlwinm((u32)r7, 3, 13, 28);      // clrlslwi r7, r7, 16, 3
    cr1 = (s32)r7 == 0;                          // cmpwi cr1, r7, 0x0
    if (cr1) goto L_803D9B0C;                    // beq cr1, .L_803D9B0C
    r7 = (uaddr)r6 + r7;                         // add r7, r6, r7
    f10 = sl_ps_fill(sl_fp_lfs(SL_PS_EA(r7, 0x0))); // lfs f10, 0x0(r7)
    f11 = sl_ps_fill(sl_fp_lfs(SL_PS_EA(r7, 0x4))); // lfs f11, 0x4(r7)
#endif
    f9 = sl_ps_merge00(f11, f10);                // ps_merge00 f9, f11, f10
    f10.ps0 = -f10.ps0;                          // fneg f10, f10
    f8 = sl_ps_merge00(f10, f11);                // ps_merge00 f8, f10, f11
    f10 = sl_ps_muls1(f8, f0);                   // ps_muls1 f10, f8, f0
    f1 = sl_ps_madds0(f9, f1, f10);              // ps_madds0 f1, f9, f1, f10
    f0 = sl_ps_merge01(f0, f1);                  // ps_merge01 f0, f0, f1
    f11 = sl_ps_muls1(f8, f2);                   // ps_muls1 f11, f8, f2
    f3 = sl_ps_madds0(f9, f3, f11);              // ps_madds0 f3, f9, f3, f11
    f2 = sl_ps_merge01(f2, f3);                  // ps_merge01 f2, f2, f3
    f12 = sl_ps_muls1(f8, f4);                   // ps_muls1 f12, f8, f4
    f5 = sl_ps_madds0(f9, f5, f12);              // ps_madds0 f5, f9, f5, f12
    f4 = sl_ps_merge01(f4, f5);                  // ps_merge01 f4, f4, f5
L_803D9B0C:
    if (!cr0) goto L_803D9A30;                   // bne .L_803D9A30
L_803D9B10:
    sl_ps_store(SL_PS_EA(r5, 0x0), f0);          // psq_st f0, 0x0(r5), 0, qr0
    sl_ps_store1(SL_PS_EA(r5, 0x8), f1);         // psq_st f1, 0x8(r5), 1, qr0
    sl_ps_store(SL_PS_EA(r5, 0x10), f2);         // psq_st f2, 0x10(r5), 0, qr0
    sl_ps_store1(SL_PS_EA(r5, 0x18), f3);        // psq_st f3, 0x18(r5), 1, qr0
    sl_ps_store(SL_PS_EA(r5, 0x20), f4);         // psq_st f4, 0x20(r5), 0, qr0
    sl_ps_store1(SL_PS_EA(r5, 0x28), f5);        // psq_st f5, 0x28(r5), 1, qr0
}
