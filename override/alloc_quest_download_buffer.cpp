// sonar-override: psov3 .text:0x8028D8B8 portability
// The importer lays out the in-game parts, pl*.nj, for the host (importer/ninja.cpp, host_ninja_file), and two
// classes' parts, plI's and plK's, then pass the 0xA000 bytes of the console's arena slot (preburst_ninja_parts_disc),
// so each slot is the host's, PREBURST_CHARACTER_SLOT_BYTES, in the arena's four functions that size it (step 16b's
// E6). Everything else is the game's. When pso-decomp names the slot's size once in CharacterLoadBuffer.h, the four
// become that name set for the host; never retired otherwise, as the host's parts are larger than the console's.
// The console's 0x28000 bytes are four slots.
#include "pso/system/memory.h"
#include "pso/ui/charcreate/CharacterLoadBuffer.h"
#include "preburst_seam.h"

void alloc_quest_download_buffer(void) {
    if (chr_select_load_buffer_base == 0) {
        if ((chr_select_load_buffer_base = static_cast<u8 *>(alloc(4 * PREBURST_CHARACTER_SLOT_BYTES))) == NULL) return;
    }
}
