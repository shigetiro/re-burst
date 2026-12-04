// sonar-override: psov3 .text:0x803E1F98 portability
// The assembly line for line (sonarlib's porting model, Inline assembly): a push, then a branch into
// identity_current_matrix_ps at identity_matrix_ps_entry, the static identity_matrix_ps_entry_regs its override
// defines, at the new top.
#include <sonar/legacy/math.h>

void push_identity_matrix_ps(void) {
    saddr *r4;
    f32 *r5, *r6;

                                  // lis r4, current_matrix@ha
    r4 = (saddr *)&current_matrix; // addi r4, r4, current_matrix@l
    r5 = (f32 *)*r4;              // lwz r5, 0x0(r4)
    r6 = SL_PS_EA(r5, 0x30);      // addi r6, r5, 0x30
    *r4 = (saddr)r6;              // stw r6, 0x0(r4)
    identity_matrix_ps_entry_regs(r6); // b identity_matrix_ps_entry
}
