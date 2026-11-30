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

u8 *reset_character_load_buffer(s32 slot) {
    u8 *address;
    s32 extended_slot;
    if (chr_select_load_buffer_base == NULL) {
        return NULL;
    }
    check_load_buffer_slot_stub(slot);
    if (slot < 4) {
        address = chr_select_load_buffer_base + slot * PREBURST_CHARACTER_SLOT_BYTES;
        chr_select_load_buffer_base_table[slot] = address;
        return address;
    }
    extended_slot = slot - 4;
    address = chr_select_load_buffer + extended_slot * PREBURST_CHARACTER_SLOT_BYTES;
    chr_select_load_buffer_table[extended_slot] = address;
    return address;
}
