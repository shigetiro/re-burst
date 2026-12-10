// sonar-override: psov3 .text:0x8028D628 portability
// Character load buffer advance: identical to CharacterLoadBuffer.cpp on desktop and matches the mapped slot base on
// Dreamcast.
#if defined(__DREAMCAST__)
#include <dolphin/os/OSAlloc.h>
#endif

u8 *advance_character_load_buffer(s32 slot, s32 size) {
    u8 *p;
    if (chr_select_load_buffer_base == NULL) {
        return NULL;
    }
    check_load_buffer_slot_stub(slot);
    if ((size < 0) || (size > CHARACTER_LOAD_SLOT_SIZE)) {
        return NULL;
    }
    size = (size + 0x1F) & ~0x1F;
    if (slot < ARRAY_COUNT(chr_select_load_buffer_base_table)) {
        p = chr_select_load_buffer_base_table[slot];
        p += size;
#if defined(__DREAMCAST__)
        s32 base_slots = (s32)(OSReferentSize(chr_select_load_buffer_base) / CHARACTER_LOAD_SLOT_SIZE);
        if (base_slots < 1) base_slots = 1;
        if (base_slots > 4) base_slots = 4;
        const s32 mapped = slot % base_slots;
        if (p >= chr_select_load_buffer_base + (mapped + 1) * CHARACTER_LOAD_SLOT_SIZE) {
            return NULL;
        }
#else
        if (p >= chr_select_load_buffer_base + (slot + 1) * CHARACTER_LOAD_SLOT_SIZE) {
            return NULL;
        }
#endif
        chr_select_load_buffer_base_table[slot] = p;
        return p;
    }
    {
        s32 j = slot - 4;
        p = chr_select_load_buffer_table[j];
        p += size;
        if (p >= chr_select_load_buffer + (j + 1) * CHARACTER_LOAD_SLOT_SIZE) {
            return NULL;
        }
        chr_select_load_buffer_table[j] = p;
    }
    return p;
}
