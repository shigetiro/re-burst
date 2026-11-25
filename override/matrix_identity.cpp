// sonar-override: psov3 .text:0x803D8CA8 portability
// The assembly line for line, onto the console's paired singles (sonarlib's porting model, Inline assembly).
#include <sonar/legacy/math.h>

void matrix_identity(MtxP m) {
    f32 (*r3)[4] = m;
    sl_ps f0, f1;

    f1 = sl_ps_fill(sl_fp_lfs(SL_PS_EA(Unit01, 0x4))); // lfs f1, Unit01+0x4@sda21(r0)
    f0 = sl_ps_sub(f1, f1);                           // ps_sub f0, f1, f1
    f1 = sl_ps_merge01(f1, f0);                       // ps_merge01 f1, f1, f0
    sl_ps_store(SL_PS_EA(r3, 0x8), f0);               // psq_st f0, 0x8(r3), 0, qr0
    sl_fp_stfs(SL_PS_EA(r3, 0x10), f0.ps0);           // stfs f0, 0x10(r3)
    sl_fp_stfs(SL_PS_EA(r3, 0x1c), f0.ps0);           // stfs f0, 0x1c(r3)
    sl_ps_store(SL_PS_EA(r3, 0x20), f0);              // psq_st f0, 0x20(r3), 0, qr0
    sl_ps_store(SL_PS_EA(r3, 0x0), f1);               // psq_st f1, 0x0(r3), 0, qr0
    sl_ps_store(SL_PS_EA(r3, 0x14), f1);              // psq_st f1, 0x14(r3), 0, qr0
    sl_ps_store(SL_PS_EA(r3, 0x28), f1);              // psq_st f1, 0x28(r3), 0, qr0
}
