// sonar-override: psov3 .text:0x8028D738 portability
// The importer lays out the in-game parts, pl*.nj, for the host (importer/ninja.cpp, host_ninja_file), and two
// classes' parts, plI's and plK's, then pass the 0xA000 bytes of the console's arena slot (preburst_ninja_parts_disc),
// so each slot is the host's, PREBURST_CHARACTER_SLOT_BYTES, in the arena's four functions that size it (step 16b's
// E6). Everything else is the game's. When pso-decomp names the slot's size once in CharacterLoadBuffer.h, the four
// become that name set for the host; never retired otherwise, as the host's parts are larger than the console's.
#include "pso/ui/charcreate/CharacterLoadBuffer.h"
#include "preburst_seam.h"

extern u8 *chr_select_load_buffer_base_table[4];
extern u8 *chr_select_load_buffer_table[8];

uaddr reset_character_load_buffer(s32 slot) {
    uaddr address;
    s32 extended_slot;
    if (chr_select_load_buffer_base == NULL) {
        return 0U;
    }
    check_load_buffer_slot_stub(slot);
    if (slot < 4) {
        address = reinterpret_cast<uaddr>(chr_select_load_buffer_base) + (u32)slot * (u32)PREBURST_CHARACTER_SLOT_BYTES;
        chr_select_load_buffer_base_table[slot] = reinterpret_cast<u8 *>(address);
        return address;
    }
    extended_slot = slot - 4;
    address = reinterpret_cast<uaddr>(chr_select_load_buffer) + (u32)extended_slot * (u32)PREBURST_CHARACTER_SLOT_BYTES;
    chr_select_load_buffer_table[extended_slot] = reinterpret_cast<u8 *>(address);
    return address;
}
