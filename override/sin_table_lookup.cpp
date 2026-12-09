// sonar-override: psov3 .text:0x803D64C0 portability
// The assembly line for line (sonarlib's porting model, Inline assembly): the angle's low 16 bits index the table's
// {sin, cos} pairs, eight bytes each.
#include <sonar/legacy/math.h>
#if defined(__DREAMCAST__)
extern void preburst_dc_fsca(s32 angle, f32 *s_out, f32 *c_out);
#endif

f32 sin_table_lookup(s32 angle) {
#if defined(__DREAMCAST__)
    f32 s, c;
    preburst_dc_fsca(angle, &s, &c);
    (void)c;
    return s;
#else
    uint32_t r3 = (uint32_t)angle;
    u8 *r6;
    uint32_t r7;
    double f1;

    r7 = sl_int_rlwinm(r3, 3, 13, 28); // clrlslwi r7, r3, 16, 3
    r6 = (u8 *)sin_cos_table;          // lis r6, sin_cos_table@ha; addi r6, r6, sin_cos_table@l; lwz r6, 0x0(r6)
    r6 = r6 + r7;                      // add r6, r6, r7
    f1 = sl_fp_lfs(SL_PS_EA(r6, 0x0)); // lfs f1, 0x0(r6)
    return (f32)f1;
#endif
}
