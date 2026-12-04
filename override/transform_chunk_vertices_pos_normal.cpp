// sonar-override: psov3 .text:0x803E3390 portability
// The assembly line for line, onto the console's paired singles (sonarlib's porting model, Inline assembly).
// Pipelined, it reads the record after the last (0x18 bytes) as the console does; it leaves each output's pad alone.
#include <sonar/legacy/math.h>

void transform_chunk_vertices_pos_normal(ChunkVertexJob *job, ChunkPairedMatrix *matrix) {
    ChunkVertexJob *r3 = job;
    ChunkPairedMatrix *r4 = matrix;
    u8 *r5, *r6;
    int32_t r7;
    uint32_t ctr;
    BOOL cr0; // its eq bit
    sl_ps f0, f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13, f14, f15, f16, f17, f18;

    r5 = r3->dst;                       // lwz r5, 0x0(r3)
    r6 = r3->src;                       // lwz r6, 0x4(r3)
    r7 = r3->count;                     // lwz r7, 0x8(r3)
    r7 = r7 - 0x1;                      // subi r7, r7, 0x1
    ctr = (uint32_t)r7;                 // mtctr r7
    f0 = sl_ps_load(SL_PS_EA(r4, 0x0)); // psq_l f0, 0x0(r4), 0, qr0
    r6 = r6 - 0x8;                      // subi r6, r6, 0x8
    f1 = sl_ps_load1(SL_PS_EA(r4, 0x8)); // psq_l f1, 0x8(r4), 1, qr0
    r5 = r5 - 0xc;                      // subi r5, r5, 0xc
    f6 = sl_ps_load(SL_PS_EA(r4, 0x24)); // psq_l f6, 0x24(r4), 0, qr0
    f8 = sl_ps_load(SL_PS_EA(r6, 0x8)); // psq_lu f8, 0x8(r6), 0, qr0
    r6 = r6 + 0x8;
    f7 = sl_ps_load1(SL_PS_EA(r4, 0x2c)); // psq_l f7, 0x2c(r4), 1, qr0
    f9 = sl_ps_load(SL_PS_EA(r6, 0x8)); // psq_lu f9, 0x8(r6), 0, qr0
    r6 = r6 + 0x8;
    f11 = sl_ps_madds0(f0, f8, f6);     // ps_madds0 f11, f0, f8, f6
    f2 = sl_ps_load(SL_PS_EA(r4, 0xc)); // psq_l f2, 0xc(r4), 0, qr0
    f12 = sl_ps_madds0(f1, f8, f7);     // ps_madds0 f12, f1, f8, f7
    f3 = sl_ps_load1(SL_PS_EA(r4, 0x14)); // psq_l f3, 0x14(r4), 1, qr0
    f13 = sl_ps_muls1(f0, f9);          // ps_muls1 f13, f0, f9
    f10 = sl_ps_load(SL_PS_EA(r6, 0x8)); // psq_lu f10, 0x8(r6), 0, qr0
    r6 = r6 + 0x8;
    f14 = sl_ps_muls1(f1, f9);          // ps_muls1 f14, f1, f9
    f5 = sl_ps_load1(SL_PS_EA(r4, 0x20)); // psq_l f5, 0x20(r4), 1, qr0
    f11 = sl_ps_madds1(f2, f8, f11);    // ps_madds1 f11, f2, f8, f11
    f12 = sl_ps_madds1(f3, f8, f12);    // ps_madds1 f12, f3, f8, f12
    f4 = sl_ps_load(SL_PS_EA(r4, 0x18)); // psq_l f4, 0x18(r4), 0, qr0
    f13 = sl_ps_madds0(f2, f10, f13);   // ps_madds0 f13, f2, f10, f13
    f8 = sl_ps_load(SL_PS_EA(r6, 0x8)); // psq_lu f8, 0x8(r6), 0, qr0
    r6 = r6 + 0x8;
    f14 = sl_ps_madds0(f3, f10, f14);   // ps_madds0 f14, f3, f10, f14
    f15 = sl_ps_madds0(f4, f9, f11);    // ps_madds0 f15, f4, f9, f11
    f16 = sl_ps_madds0(f5, f9, f12);    // ps_madds0 f16, f5, f9, f12
    f9 = sl_ps_load(SL_PS_EA(r6, 0x8)); // psq_lu f9, 0x8(r6), 0, qr0
    r6 = r6 + 0x8;
    f17 = sl_ps_madds1(f4, f10, f13);   // ps_madds1 f17, f4, f10, f13
    f18 = sl_ps_madds1(f5, f10, f14);   // ps_madds1 f18, f5, f10, f14
    f10 = sl_ps_load(SL_PS_EA(r6, 0x8)); // psq_lu f10, 0x8(r6), 0, qr0
    r6 = r6 + 0x8;
    cr0 = r7 == 0;                      // cmpwi r7, 0x0
    if (cr0) goto L_803E3484;           // beq .L_803E3484
L_803E3434:
    f11 = sl_ps_madds0(f0, f8, f6);     // ps_madds0 f11, f0, f8, f6
    sl_ps_store(SL_PS_EA(r5, 0xc), f15); // psq_stu f15, 0xc(r5), 0, qr0
    r5 = r5 + 0xc;
    f12 = sl_ps_madds0(f1, f8, f7);     // ps_madds0 f12, f1, f8, f7
    sl_ps_store1(SL_PS_EA(r5, 0x8), f16); // psq_stu f16, 0x8(r5), 1, qr0
    r5 = r5 + 0x8;
    f13 = sl_ps_muls1(f0, f9);          // ps_muls1 f13, f0, f9
    sl_ps_store(SL_PS_EA(r5, 0x4), f17); // psq_stu f17, 0x4(r5), 0, qr0
    r5 = r5 + 0x4;
    f14 = sl_ps_muls1(f1, f9);          // ps_muls1 f14, f1, f9
    sl_ps_store1(SL_PS_EA(r5, 0x8), f18); // psq_stu f18, 0x8(r5), 1, qr0
    r5 = r5 + 0x8;
    f11 = sl_ps_madds1(f2, f8, f11);    // ps_madds1 f11, f2, f8, f11
    f12 = sl_ps_madds1(f3, f8, f12);    // ps_madds1 f12, f3, f8, f12
    f8 = sl_ps_load(SL_PS_EA(r6, 0x8)); // psq_lu f8, 0x8(r6), 0, qr0
    r6 = r6 + 0x8;
    f13 = sl_ps_madds0(f2, f10, f13);   // ps_madds0 f13, f2, f10, f13
    f14 = sl_ps_madds0(f3, f10, f14);   // ps_madds0 f14, f3, f10, f14
    f15 = sl_ps_madds0(f4, f9, f11);    // ps_madds0 f15, f4, f9, f11
    f16 = sl_ps_madds0(f5, f9, f12);    // ps_madds0 f16, f5, f9, f12
    f9 = sl_ps_load(SL_PS_EA(r6, 0x8)); // psq_lu f9, 0x8(r6), 0, qr0
    r6 = r6 + 0x8;
    f17 = sl_ps_madds1(f4, f10, f13);   // ps_madds1 f17, f4, f10, f13
    f18 = sl_ps_madds1(f5, f10, f14);   // ps_madds1 f18, f5, f10, f14
    f10 = sl_ps_load(SL_PS_EA(r6, 0x8)); // psq_lu f10, 0x8(r6), 0, qr0
    r6 = r6 + 0x8;
    if (--ctr != 0) goto L_803E3434;    // bdnz .L_803E3434
L_803E3484:
    sl_ps_store(SL_PS_EA(r5, 0xc), f15); // psq_stu f15, 0xc(r5), 0, qr0
    r5 = r5 + 0xc;
    sl_ps_store1(SL_PS_EA(r5, 0x8), f16); // psq_stu f16, 0x8(r5), 1, qr0
    r5 = r5 + 0x8;
    sl_ps_store(SL_PS_EA(r5, 0x4), f17); // psq_stu f17, 0x4(r5), 0, qr0
    r5 = r5 + 0x4;
    sl_ps_store1(SL_PS_EA(r5, 0x8), f18); // psq_stu f18, 0x8(r5), 1, qr0
    r5 = r5 + 0x8;
}
