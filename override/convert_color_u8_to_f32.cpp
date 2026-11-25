// sonar-override: psov3 .text:0x803D8008 portability
// The assembly line for line, onto the console's paired singles (sonarlib's porting model, Inline assembly). GQR1 is
// u8 with a scale of 8: a channel is loaded divided by 256, so 255 gives 255/256, not 1.0.
#include <sonar/legacy/math.h>

void convert_color_u8_to_f32(const struct _GXColor *src, NJS_ARGB *dst) {
    const struct _GXColor *r3 = src;
    NJS_ARGB *r4 = dst;
    sl_ps f0;

    uint32_t gqr1 = 0x08040804;                 // li r0, 0x804; oris r0, r0, 0x804; mtspr GQR1, r0
    f0 = sl_ps_psq_l(SL_PS_EA(r3, 0x3), 1, gqr1); // psq_l f0, 0x3(r3), 1, qr1
    sl_fp_stfs(SL_PS_EA(r4, 0x0), f0.ps0);      // stfs f0, 0x0(r4)
    f0 = sl_ps_psq_l(SL_PS_EA(r3, 0x0), 0, gqr1); // psq_l f0, 0x0(r3), 0, qr1
    sl_ps_store(SL_PS_EA(r4, 0x4), f0);         // psq_st f0, 0x4(r4), 0, qr0
    f0 = sl_ps_psq_l(SL_PS_EA(r3, 0x2), 1, gqr1); // psq_l f0, 0x2(r3), 1, qr1
    sl_fp_stfs(SL_PS_EA(r4, 0xc), f0.ps0);      // stfs f0, 0xc(r4)
}
