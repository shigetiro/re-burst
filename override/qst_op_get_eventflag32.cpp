// sonar-override: psov3 .text:0x801EAA34 portability
// SystemSaveData's event_flags are bytes that quests read and set one at a time (get_eventflag, set_eventflag)
// and, by these opcodes, four or two at a time at any index, which the console did in its byte order: the value's
// high byte at the lower index. A host copy of the value's bytes would put its low byte there, so a flag set as a
// word would read back as other bytes. The value is stored and read big-endian, keeping the flags' bytes the
// console's in the save too. Retired when the decomp reads and writes the flags through a big-endian accessor
// (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
#include <sonar/endian.h>

void qst_op_get_eventflag32(u8 a0, u8 a1) {
    s32 v;
    qst_registers[a1].i = 0;
    SystemSaveData *w = TAdSinglePlyChrSelectGC::get_global_state();
    if (w != NULL) {
        s32 i = qst_registers[a0].i;
        if (i >= 0 && i < 253) {  // room for the 4-byte access in event_flags[256]
            v = (s32)sl_load_be32(&w->event_flags[i]);
            qst_registers[a1].i = v;
        }
    }
}
