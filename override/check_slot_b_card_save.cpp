// sonar-override: psov3 .text:0x801FD814 portability
// The slot B system file keeps the card's serial number as the console laid the SDK's u64 in memory, big-endian
// (override/TAdSinglePlyChrSelectGC_reset_save_header.cpp). The console compares those bytes with its u64's, one at a
// time; on a little-endian host the u64's bytes are its other end, so the bytes are read back by value, big-endian,
// and the values compared: a file the console wrote on this card still matches it. pre:burst's builds before 89b3ced
// wrote the u64's bytes as the host laid them, low byte first, so a file whose bytes are the serial low byte first is
// the card's too, and its serial is put back high byte first, as the game's next save of the system file stores it
// (override/check_slot_a_card_save.cpp). Retired when the decomp compares the serial number by value (sl_load_be64 or
// a byte-index macro, pso-decomp-puns-e8000a1d.md) and no system file of those builds is left. Everything else is the
// game's.
#include <sonar/endian.h>

card_save_check check_slot_b_card_save(void) {
    u64 serial_number;
    CharacterFile *p = secondary_card_character_save_buffer;
    if (p == 0)
        return CARD_SAVE_CHECK_NO_DATA;
    if (TAdSinglePlyChrSelectGC::init_and_register(p) == 0)
        return CARD_SAVE_CHECK_CORRUPT;
    TAdPlayerLoadGC::reset_load_state(1, &serial_number);
    if (sl_load_be64(secondary_card_system_save_payload->serial_number) != serial_number) {
        if (sl_load_le64(secondary_card_system_save_payload->serial_number) != serial_number)
            return CARD_SAVE_CHECK_CORRUPT;
        sl_store_be64(secondary_card_system_save_payload->serial_number, serial_number);
    }
    if (has_valid_slot(secondary_card_character_save_buffer))
        return CARD_SAVE_CHECK_BAD_MAGIC;
    return CARD_SAVE_CHECK_OK;
}
