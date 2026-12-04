// sonar-override: psov3 .text:0x801EB508 portability
// SystemSaveData's event_flags are bytes that quests read and set one at a time (get_eventflag, set_eventflag)
// and, by these opcodes, four or two at a time at any index, which the console did in its byte order: the value's
// high byte at the lower index. A host copy of the value's bytes would put its low byte there, so a flag set as a
// word would read back as other bytes. The value is stored and read big-endian, keeping the flags' bytes the
// console's in the save too. Retired when the decomp reads and writes the flags through a big-endian accessor
// (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
#include <sonar/endian.h>

void qst_op_set_eventflag32() {
    u32 i = (u32)qst_args[0].i;
    s32 v = qst_args[1].i;
    SystemSaveData *w = TAdSinglePlyChrSelectGC::get_global_state();
    if (w != NULL && i < 253) {  // room for the 4-byte access in event_flags[256]
        sl_store_be32(&w->event_flags[i], (u32)v);
    }
}
