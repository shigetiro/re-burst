// sonar-override: psov3 .text:0x803E1F60 portability
// The assembly line for line, onto the console's paired singles (sonarlib's porting model, Inline assembly).
// push_identity_matrix_ps enters at identity_matrix_ps_entry, the static identity_matrix_ps_entry_regs below, with r6.
#include <sonar/legacy/math.h>

// identity_matrix_ps_entry: the identity at r6.
static void identity_matrix_ps_entry_regs(f32 *r6) {
    sl_ps f0, f1;

    f1 = sl_ps_fill(sl_fp_lfs(SL_PS_EA(identity_matrix_ps_constants, 0x4))); // lfs f1, identity_matrix_ps_constants+0x4@sda21(r0)
    f0 = sl_ps_sub(f1, f1);                               // ps_sub f0, f1, f1
    f1 = sl_ps_merge01(f1, f0);                           // ps_merge01 f1, f1, f0
    sl_ps_store(SL_PS_EA(r6, 0x8), f0);                   // psq_st f0, 0x8(r6), 0, qr0
    sl_fp_stfs(SL_PS_EA(r6, 0x10), f0.ps0);               // stfs f0, 0x10(r6)
    sl_fp_stfs(SL_PS_EA(r6, 0x1c), f0.ps0);               // stfs f0, 0x1c(r6)
    sl_ps_store(SL_PS_EA(r6, 0x20), f0);                  // psq_st f0, 0x20(r6), 0, qr0
    sl_ps_store(SL_PS_EA(r6, 0x0), f1);                   // psq_st f1, 0x0(r6), 0, qr0
    sl_ps_store(SL_PS_EA(r6, 0x14), f1);                  // psq_st f1, 0x14(r6), 0, qr0
    sl_ps_store(SL_PS_EA(r6, 0x28), f1);                  // psq_st f1, 0x28(r6), 0, qr0
}

void identity_current_matrix_ps(void) {
    saddr *r4;
    f32 *r6;

                                  // lis r4, current_matrix@ha
    r4 = (saddr *)&current_matrix; // addi r4, r4, current_matrix@l
    r6 = (f32 *)*r4;              // lwz r6, 0x0(r4)
    identity_matrix_ps_entry_regs(r6); // identity_matrix_ps_entry:
}
