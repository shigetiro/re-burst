// sonar-override: psov3 .text:0x803E3110 portability
// The assembly line for line, onto the console's paired singles (sonarlib's porting model, Inline assembly). GQR1 is
// s16 with a scale of 8, the weight. Pipelined, it reads the record after the last (0x1c bytes) as the console does.
#include <sonar/legacy/math.h>

void transform_chunk_vertices_weighted(ChunkVertexJob *job, ChunkPairedMatrix *matrix, u32 accumulate) {
    ChunkVertexJob *r3 = job;
    u8 *r4 = (u8 *)matrix;
    uint32_t r5 = accumulate;
    u8 *r6, *r7, *r9;
    int32_t r8;
    uint32_t r10;
    uint32_t ctr;
    BOOL cr0; // its eq bit
    sl_ps f0, f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13, f14, f15, f16, f17, f18, f19, f20, f21, f22, f23;

    r9 = r3->dst;                               // lwz r9, 0x0(r3)
    r7 = r3->src;                               // lwz r7, 0x4(r3)
    r8 = r3->count;                             // lwz r8, 0x8(r3)
    uint32_t gqr1 = 0x08070807;                 // li r0, 0x807; oris r0, r0, 0x807; mtspr GQR1, r0
    r8 = r8 - 0x1;                              // subi r8, r8, 0x1
    ctr = (uint32_t)r8;                         // mtctr r8
    f0 = sl_ps_load(SL_PS_EA(r4, 0x0));         // psq_l f0, 0x0(r4), 0, qr0
    f1 = sl_ps_load1(SL_PS_EA(r4, 0x8));        // psq_l f1, 0x8(r4), 1, qr0
    f6 = sl_ps_load(SL_PS_EA(r4, 0x24));        // psq_l f6, 0x24(r4), 0, qr0
    f8 = sl_ps_load(SL_PS_EA(r7, 0x0));         // psq_l f8, 0x0(r7), 0, qr0
    f7 = sl_ps_load1(SL_PS_EA(r4, 0x2c));       // psq_l f7, 0x2c(r4), 1, qr0
    f9 = sl_ps_load(SL_PS_EA(r7, 0x8));         // psq_lu f9, 0x8(r7), 0, qr0
    r7 = r7 + 0x8;
    f11 = sl_ps_madds0(f0, f8, f6);             // ps_madds0 f11, f0, f8, f6
    f2 = sl_ps_load(SL_PS_EA(r4, 0xc));         // psq_l f2, 0xc(r4), 0, qr0
    f12 = sl_ps_madds0(f1, f8, f7);             // ps_madds0 f12, f1, f8, f7
    f3 = sl_ps_load1(SL_PS_EA(r4, 0x14));       // psq_l f3, 0x14(r4), 1, qr0
    f13 = sl_ps_muls1(f0, f9);                  // ps_muls1 f13, f0, f9
    f10 = sl_ps_load(SL_PS_EA(r7, 0x8));        // psq_lu f10, 0x8(r7), 0, qr0
    r7 = r7 + 0x8;
    f14 = sl_ps_muls1(f1, f9);                  // ps_muls1 f14, f1, f9
    f5 = sl_ps_load1(SL_PS_EA(r4, 0x20));       // psq_l f5, 0x20(r4), 1, qr0
    f19 = sl_ps_psq_l(SL_PS_EA(r7, 0x8), 1, gqr1); // psq_lu f19, 0x8(r7), 1, qr1
    r7 = r7 + 0x8;
    r10 = *(u16 *)(r7 + 0x2);                   // lhzu r10, 0x2(r7)
    r7 = r7 + 0x2;
    r10 = r10 << 5;                             // slwi r10, r10, 5
    r6 = r9 + r10;                              // add r6, r9, r10
    f11 = sl_ps_madds1(f2, f8, f11);            // ps_madds1 f11, f2, f8, f11
    f12 = sl_ps_madds1(f3, f8, f12);            // ps_madds1 f12, f3, f8, f12
    f4 = sl_ps_load(SL_PS_EA(r4, 0x18));        // psq_l f4, 0x18(r4), 0, qr0
    f13 = sl_ps_madds0(f2, f10, f13);           // ps_madds0 f13, f2, f10, f13
    f8 = sl_ps_load(SL_PS_EA(r7, 0x2));         // psq_lu f8, 0x2(r7), 0, qr0
    r7 = r7 + 0x2;
    f14 = sl_ps_madds0(f3, f10, f14);           // ps_madds0 f14, f3, f10, f14
    cr0 = (int32_t)r5 == 0;                     // cmpwi r5, 0x0
    if (!cr0) goto L_803E327C;                  // bne .L_803E327C
    f11 = sl_ps_madds0(f4, f9, f11);            // ps_madds0 f11, f4, f9, f11
    f12 = sl_ps_madds0(f5, f9, f12);            // ps_madds0 f12, f5, f9, f12
    f13 = sl_ps_madds1(f4, f10, f13);           // ps_madds1 f13, f4, f10, f13
    f14 = sl_ps_madds1(f5, f10, f14);           // ps_madds1 f14, f5, f10, f14
    f9 = sl_ps_load(SL_PS_EA(r7, 0x8));         // psq_lu f9, 0x8(r7), 0, qr0
    r7 = r7 + 0x8;
    f15 = sl_ps_muls0(f11, f19);                // ps_muls0 f15, f11, f19
    f16 = sl_ps_muls0(f12, f19);                // ps_muls0 f16, f12, f19
    f10 = sl_ps_load(SL_PS_EA(r7, 0x8));        // psq_lu f10, 0x8(r7), 0, qr0
    r7 = r7 + 0x8;
    f17 = sl_ps_muls0(f13, f19);                // ps_muls0 f17, f13, f19
    f18 = sl_ps_muls0(f14, f19);                // ps_muls0 f18, f14, f19
    f19 = sl_ps_psq_l(SL_PS_EA(r7, 0x8), 1, gqr1); // psq_lu f19, 0x8(r7), 1, qr1
    r7 = r7 + 0x8;
    r10 = *(u16 *)(r7 + 0x2);                   // lhzu r10, 0x2(r7)
    r7 = r7 + 0x2;
    r10 = r10 << 5;                             // slwi r10, r10, 5
    r4 = r9 + r10;                              // add r4, r9, r10
    cr0 = r8 == 0;                              // cmpwi r8, 0x0
    if (cr0) goto L_803E3350;                   // beq .L_803E3350
L_803E3204:
    f11 = sl_ps_madds0(f0, f8, f6);             // ps_madds0 f11, f0, f8, f6
    sl_ps_store(SL_PS_EA(r6, 0x0), f15);        // psq_st f15, 0x0(r6), 0, qr0
    f12 = sl_ps_madds0(f1, f8, f7);             // ps_madds0 f12, f1, f8, f7
    sl_ps_store1(SL_PS_EA(r6, 0x8), f16);       // psq_st f16, 0x8(r6), 1, qr0
    f13 = sl_ps_muls1(f0, f9);                  // ps_muls1 f13, f0, f9
    sl_ps_store(SL_PS_EA(r6, 0xc), f17);        // psq_st f17, 0xc(r6), 0, qr0
    f14 = sl_ps_muls1(f1, f9);                  // ps_muls1 f14, f1, f9
    sl_ps_store1(SL_PS_EA(r6, 0x14), f18);      // psq_st f18, 0x14(r6), 1, qr0
    f11 = sl_ps_madds1(f2, f8, f11);            // ps_madds1 f11, f2, f8, f11
    f12 = sl_ps_madds1(f3, f8, f12);            // ps_madds1 f12, f3, f8, f12
    f8 = sl_ps_load(SL_PS_EA(r7, 0x2));         // psq_lu f8, 0x2(r7), 0, qr0
    r7 = r7 + 0x2;
    f13 = sl_ps_madds0(f2, f10, f13);           // ps_madds0 f13, f2, f10, f13
    f14 = sl_ps_madds0(f3, f10, f14);           // ps_madds0 f14, f3, f10, f14
    f11 = sl_ps_madds0(f4, f9, f11);            // ps_madds0 f11, f4, f9, f11
    f12 = sl_ps_madds0(f5, f9, f12);            // ps_madds0 f12, f5, f9, f12
    f13 = sl_ps_madds1(f4, f10, f13);           // ps_madds1 f13, f4, f10, f13
    f14 = sl_ps_madds1(f5, f10, f14);           // ps_madds1 f14, f5, f10, f14
    r6 = r4;                                    // mr r6, r4
    f15 = sl_ps_muls0(f11, f19);                // ps_muls0 f15, f11, f19
    f16 = sl_ps_muls0(f12, f19);                // ps_muls0 f16, f12, f19
    f9 = sl_ps_load(SL_PS_EA(r7, 0x8));         // psq_lu f9, 0x8(r7), 0, qr0
    r7 = r7 + 0x8;
    f17 = sl_ps_muls0(f13, f19);                // ps_muls0 f17, f13, f19
    f18 = sl_ps_muls0(f14, f19);                // ps_muls0 f18, f14, f19
    f10 = sl_ps_load(SL_PS_EA(r7, 0x8));        // psq_lu f10, 0x8(r7), 0, qr0
    r7 = r7 + 0x8;
    f19 = sl_ps_psq_l(SL_PS_EA(r7, 0x8), 1, gqr1); // psq_lu f19, 0x8(r7), 1, qr1
    r7 = r7 + 0x8;
    r10 = *(u16 *)(r7 + 0x2);                   // lhzu r10, 0x2(r7)
    r7 = r7 + 0x2;
    r10 = r10 << 5;                             // slwi r10, r10, 5
    r4 = r9 + r10;                              // add r4, r9, r10
    if (--ctr != 0) goto L_803E3204;            // bdnz .L_803E3204
    goto L_803E3350;                            // b .L_803E3350
L_803E327C:
    f20 = sl_ps_load(SL_PS_EA(r6, 0x0));        // psq_l f20, 0x0(r6), 0, qr0
    f11 = sl_ps_madds0(f4, f9, f11);            // ps_madds0 f11, f4, f9, f11
    f21 = sl_ps_load1(SL_PS_EA(r6, 0x8));       // psq_l f21, 0x8(r6), 1, qr0
    f12 = sl_ps_madds0(f5, f9, f12);            // ps_madds0 f12, f5, f9, f12
    f22 = sl_ps_load(SL_PS_EA(r6, 0xc));        // psq_l f22, 0xc(r6), 0, qr0
    f13 = sl_ps_madds1(f4, f10, f13);           // ps_madds1 f13, f4, f10, f13
    f23 = sl_ps_load1(SL_PS_EA(r6, 0x14));      // psq_l f23, 0x14(r6), 1, qr0
    f14 = sl_ps_madds1(f5, f10, f14);           // ps_madds1 f14, f5, f10, f14
    f9 = sl_ps_load(SL_PS_EA(r7, 0x8));         // psq_lu f9, 0x8(r7), 0, qr0
    r7 = r7 + 0x8;
    f15 = sl_ps_madds0(f11, f19, f20);          // ps_madds0 f15, f11, f19, f20
    f16 = sl_ps_madds0(f12, f19, f21);          // ps_madds0 f16, f12, f19, f21
    f10 = sl_ps_load(SL_PS_EA(r7, 0x8));        // psq_lu f10, 0x8(r7), 0, qr0
    r7 = r7 + 0x8;
    f17 = sl_ps_madds0(f13, f19, f22);          // ps_madds0 f17, f13, f19, f22
    f18 = sl_ps_madds0(f14, f19, f23);          // ps_madds0 f18, f14, f19, f23
    cr0 = r8 == 0;                              // cmpwi r8, 0x0
    if (cr0) goto L_803E3350;                   // beq .L_803E3350
    f19 = sl_ps_psq_l(SL_PS_EA(r7, 0x8), 1, gqr1); // psq_lu f19, 0x8(r7), 1, qr1
    r7 = r7 + 0x8;
    r10 = *(u16 *)(r7 + 0x2);                   // lhzu r10, 0x2(r7)
    r7 = r7 + 0x2;
    r10 = r10 << 5;                             // slwi r10, r10, 5
    r4 = r9 + r10;                              // add r4, r9, r10
L_803E32CC:
    f11 = sl_ps_madds0(f0, f8, f6);             // ps_madds0 f11, f0, f8, f6
    sl_ps_store(SL_PS_EA(r6, 0x0), f15);        // psq_st f15, 0x0(r6), 0, qr0
    f12 = sl_ps_madds0(f1, f8, f7);             // ps_madds0 f12, f1, f8, f7
    sl_ps_store1(SL_PS_EA(r6, 0x8), f16);       // psq_st f16, 0x8(r6), 1, qr0
    f13 = sl_ps_muls1(f0, f9);                  // ps_muls1 f13, f0, f9
    sl_ps_store(SL_PS_EA(r6, 0xc), f17);        // psq_st f17, 0xc(r6), 0, qr0
    f14 = sl_ps_muls1(f1, f9);                  // ps_muls1 f14, f1, f9
    sl_ps_store1(SL_PS_EA(r6, 0x14), f18);      // psq_st f18, 0x14(r6), 1, qr0
    f11 = sl_ps_madds1(f2, f8, f11);            // ps_madds1 f11, f2, f8, f11
    f12 = sl_ps_madds1(f3, f8, f12);            // ps_madds1 f12, f3, f8, f12
    f8 = sl_ps_load(SL_PS_EA(r7, 0x2));         // psq_lu f8, 0x2(r7), 0, qr0
    r7 = r7 + 0x2;
    f13 = sl_ps_madds0(f2, f10, f13);           // ps_madds0 f13, f2, f10, f13
    f14 = sl_ps_madds0(f3, f10, f14);           // ps_madds0 f14, f3, f10, f14
    f20 = sl_ps_load(SL_PS_EA(r4, 0x0));        // psq_l f20, 0x0(r4), 0, qr0
    f11 = sl_ps_madds0(f4, f9, f11);            // ps_madds0 f11, f4, f9, f11
    f21 = sl_ps_load1(SL_PS_EA(r4, 0x8));       // psq_l f21, 0x8(r4), 1, qr0
    f12 = sl_ps_madds0(f5, f9, f12);            // ps_madds0 f12, f5, f9, f12
    f22 = sl_ps_load(SL_PS_EA(r4, 0xc));        // psq_l f22, 0xc(r4), 0, qr0
    f13 = sl_ps_madds1(f4, f10, f13);           // ps_madds1 f13, f4, f10, f13
    f23 = sl_ps_load1(SL_PS_EA(r4, 0x14));      // psq_l f23, 0x14(r4), 1, qr0
    f14 = sl_ps_madds1(f5, f10, f14);           // ps_madds1 f14, f5, f10, f14
    r6 = r4;                                    // mr r6, r4
    f15 = sl_ps_madds0(f11, f19, f20);          // ps_madds0 f15, f11, f19, f20
    f16 = sl_ps_madds0(f12, f19, f21);          // ps_madds0 f16, f12, f19, f21
    f9 = sl_ps_load(SL_PS_EA(r7, 0x8));         // psq_lu f9, 0x8(r7), 0, qr0
    r7 = r7 + 0x8;
    f17 = sl_ps_madds0(f13, f19, f22);          // ps_madds0 f17, f13, f19, f22
    f18 = sl_ps_madds0(f14, f19, f23);          // ps_madds0 f18, f14, f19, f23
    f10 = sl_ps_load(SL_PS_EA(r7, 0x8));        // psq_lu f10, 0x8(r7), 0, qr0
    r7 = r7 + 0x8;
    f19 = sl_ps_psq_l(SL_PS_EA(r7, 0x8), 1, gqr1); // psq_lu f19, 0x8(r7), 1, qr1
    r7 = r7 + 0x8;
    r10 = *(u16 *)(r7 + 0x2);                   // lhzu r10, 0x2(r7)
    r7 = r7 + 0x2;
    r10 = r10 << 5;                             // slwi r10, r10, 5
    r4 = r9 + r10;                              // add r4, r9, r10
    if (--ctr != 0) goto L_803E32CC;            // bdnz .L_803E32CC
L_803E3350:
    sl_ps_store(SL_PS_EA(r6, 0x0), f15);        // psq_st f15, 0x0(r6), 0, qr0
    sl_ps_store1(SL_PS_EA(r6, 0x8), f16);       // psq_st f16, 0x8(r6), 1, qr0
    sl_ps_store(SL_PS_EA(r6, 0xc), f17);        // psq_st f17, 0xc(r6), 0, qr0
    sl_ps_store1(SL_PS_EA(r6, 0x14), f18);      // psq_st f18, 0x14(r6), 1, qr0
}
