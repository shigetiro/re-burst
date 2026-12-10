// sonar-override: psov3 .text:0x8028D738 portability
// Character load buffer reset: identical to CharacterLoadBuffer.cpp on desktop and wraps slot index to the allocated
// slot count on Dreamcast.
#if defined(__DREAMCAST__)
#include <dolphin/os/OSAlloc.h>
#endif

u8 *reset_character_load_buffer(s32 slot) {
    u8 *address;
    s32 extended_slot;
    if (chr_select_load_buffer_base == NULL) {
        return NULL;
    }
    check_load_buffer_slot_stub(slot);
    if (slot < ARRAY_COUNT(chr_select_load_buffer_base_table)) {
#if defined(__DREAMCAST__)
        s32 base_slots = (s32)(OSReferentSize(chr_select_load_buffer_base) / CHARACTER_LOAD_SLOT_SIZE);
        if (base_slots < 1) base_slots = 1;
        if (base_slots > 4) base_slots = 4;
        const s32 mapped = slot % base_slots;
        address = chr_select_load_buffer_base + mapped * CHARACTER_LOAD_SLOT_SIZE;
#else
        address = chr_select_load_buffer_base + slot * CHARACTER_LOAD_SLOT_SIZE;
#endif
        chr_select_load_buffer_base_table[slot] = address;
        return address;
    }
    extended_slot = slot - 4;
    address = chr_select_load_buffer + extended_slot * CHARACTER_LOAD_SLOT_SIZE;
    chr_select_load_buffer_table[extended_slot] = address;
    return address;
}
