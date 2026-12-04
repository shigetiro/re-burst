// sonar-override: psov3 .text:0x803E1E74 portability
// The assembly line for line, onto the console's paired singles (sonarlib's porting model, Inline assembly): the 3x4
// matrix's floats rewritten column by column. push_reordered_matrix_ps enters at reorder_matrix_ps_entry, the static
// reorder_matrix_ps_entry_regs.
#include <sonar/legacy/math.h>

// reorder_matrix_ps_entry: r5's matrix to r6's, which may be the same, since every load comes before the stores.
static void reorder_matrix_ps_entry_regs(f32 *r5, f32 *r6) {
    sl_ps f0, f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f12;

    f0 = sl_ps_load(SL_PS_EA(r5, 0x0)); // psq_l f0, 0x0(r5), 0, qr0
    f2 = sl_ps_load(SL_PS_EA(r5, 0x10)); // psq_l f2, 0x10(r5), 0, qr0
    f4 = sl_ps_load(SL_PS_EA(r5, 0x20)); // psq_l f4, 0x20(r5), 0, qr0
    f1 = sl_ps_load(SL_PS_EA(r5, 0x8)); // psq_l f1, 0x8(r5), 0, qr0
    f6 = sl_ps_merge00(f0, f2);        // ps_merge00 f6, f0, f2
    f3 = sl_ps_load(SL_PS_EA(r5, 0x18)); // psq_l f3, 0x18(r5), 0, qr0
    f12 = sl_ps_merge01(f4, f0);       // ps_merge01 f12, f4, f0
    f5 = sl_ps_load(SL_PS_EA(r5, 0x28)); // psq_l f5, 0x28(r5), 0, qr0
    f7 = sl_ps_merge11(f2, f4);        // ps_merge11 f7, f2, f4
    sl_ps_store(SL_PS_EA(r6, 0x0), f6); // psq_st f6, 0x0(r6), 0, qr0
    f8 = sl_ps_merge00(f1, f3);        // ps_merge00 f8, f1, f3
    sl_ps_store(SL_PS_EA(r6, 0x8), f12); // psq_st f12, 0x8(r6), 0, qr0
    f9 = sl_ps_merge01(f5, f1);        // ps_merge01 f9, f5, f1
    sl_ps_store(SL_PS_EA(r6, 0x10), f7); // psq_st f7, 0x10(r6), 0, qr0
    f10 = sl_ps_merge11(f3, f5);       // ps_merge11 f10, f3, f5
    sl_ps_store(SL_PS_EA(r6, 0x18), f8); // psq_st f8, 0x18(r6), 0, qr0
    sl_ps_store(SL_PS_EA(r6, 0x20), f9); // psq_st f9, 0x20(r6), 0, qr0
    sl_ps_store(SL_PS_EA(r6, 0x28), f10); // psq_st f10, 0x28(r6), 0, qr0
}

void reorder_current_matrix_ps(void) {
    saddr *r4;
    f32 *r5, *r6;

                                     // lis r4, current_matrix@ha
    r4 = (saddr *)&current_matrix; // addi r4, r4, current_matrix@l
    r5 = (f32 *)*r4;                 // lwz r5, 0x0(r4)
    r6 = r5;                         // mr r6, r5
    reorder_matrix_ps_entry_regs(r5, r6); // reorder_matrix_ps_entry:
}
