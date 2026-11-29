// sonar-override: psov3 .text:0x802012AC portability
// The system save's header, reset as the game's own does, with the date read into a DateStamp. The decompilation's
// local for it is an unsigned long long, whose 8 bytes the game's 10-byte DateStamp write overruns: on the console the
// frame's slot had 16 bytes (sp+16 to sp+31), so the 2 bytes past it landed in the frame's own padding; on the host
// they land in whatever the compiler puts next. Found by ./osp sanitize as a stack-buffer-overflow at getDateStamp.
#include <string.h>

#include "pso/enemy/BattleParamTables.h"
#include "pso/system/TLanguage.h"
#include "pso/system/date.h"
#include "pso/ui/frontend/TAdPlayerLoadGC.h"
#include "pso/ui/frontend/TAdSinglePlyChrSelectGC.h"
#include "types.h"

void TAdSinglePlyChrSelectGC::reset_save_header() {
    DateStamp now;
    u64 serial_number;
    memset(system_save_payload, 0, 0x11C);
    system_save_payload->music_stream_gain = -0x32;
    system_save_payload->cue_stream_gain = 0;
    system_save_payload->language = TLanguage::get_default_language();
    system_save_payload->clock_offset_frames = default_clock_offset_frames();
    system_save_payload->udp_option = 0;
    system_save_payload->surround_sound = 0;
    TAdPlayerLoadGC::reset_load_state(0, &serial_number);
    memmove(&system_save_payload->serial_number, &serial_number, sizeof(serial_number));
    getDateStamp(&now);
    DateToSeconds(&now, (int *)&system_save_payload->serial_seed);
}
