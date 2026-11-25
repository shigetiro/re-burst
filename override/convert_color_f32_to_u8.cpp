// sonar-override: psov3 .text:0x803D7FE0 portability
// The assembly line for line, onto the console's paired singles (sonarlib's porting model, Inline assembly). GQR1 is
// u8 with a scale of 8: a channel is stored times 256, clamped to 0..255 and truncated, so 1.0 gives 255.
#include <sonar/legacy/math.h>

void convert_color_f32_to_u8(const NJS_ARGB *src, struct _GXColor *dst) {
    const NJS_ARGB *r3 = src;
    struct _GXColor *r4 = dst;
    sl_ps f0;

    uint32_t gqr1 = 0x08040804;                 // li r0, 0x804; oris r0, r0, 0x804; mtspr GQR1, r0
    f0 = sl_ps_fill(sl_fp_lfs(SL_PS_EA(r3, 0x0))); // lfs f0, 0x0(r3)
    sl_ps_psq_st(SL_PS_EA(r4, 0x3), f0, 1, gqr1); // psq_st f0, 0x3(r4), 1, qr1
    f0 = sl_ps_load(SL_PS_EA(r3, 0x4));         // psq_l f0, 0x4(r3), 0, qr0
    sl_ps_psq_st(SL_PS_EA(r4, 0x0), f0, 0, gqr1); // psq_st f0, 0x0(r4), 0, qr1
    f0 = sl_ps_fill(sl_fp_lfs(SL_PS_EA(r3, 0xc))); // lfs f0, 0xc(r3)
    sl_ps_psq_st(SL_PS_EA(r4, 0x2), f0, 1, gqr1); // psq_st f0, 0x2(r4), 1, qr1
}
