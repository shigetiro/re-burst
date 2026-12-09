// sonar-override: psov3 .text:0x803DD4EC portability
// Sin/cos table init: identical to gjSystem.c on desktop, and skipped on Dreamcast where SH-4's hardware FSCA
// instruction evaluates 16-bit binary angles directly in 1-3 cycles, reclaiming 512 KiB of permanent Main RAM.
#if !defined(__DREAMCAST__)
#include <math.h>
#else
// Non-inlined pure-float wrapper so GCC (-m4-single) always guarantees FPSCR.PR == 0 at entry before executing FSCA,
// even when called from paired-single helpers that touch double-precision values.
__attribute__((noinline)) void preburst_dc_fsca(s32 angle, f32 *s_out, f32 *c_out) {
    register float s __asm__("fr0");
    register float c __asm__("fr1");
    __asm__("lds %2, fpul\n\t"
            "fsca fpul, dr0\n\t"
            : "=f"(s), "=f"(c)
            : "r"(angle & 0xFFFF)
            : "fpul");
    *s_out = s;
    *c_out = c;
}
#endif

void init_sin_cos_table(void) {
#if defined(__DREAMCAST__)
    sin_cos_table = NULL;
#else
    s32 j;
    SinCosPair *p;
    s32 i;
    SinCosPair *table;
    f32 angle;
    table = (SinCosPair *)OSGetArenaLo();
    OSSetArenaLo(table + 0x10000);
    sin_cos_table = table;
    p = table;
    for (i = 0, j = 0; i < 0x10000; j += 2, i++) {
        angle = (3.14159203f * (f32)j) / 65536.0f;
        p->sin = sin(angle);
        p->cos = cos(angle);
        p++;
    }
#endif
}
