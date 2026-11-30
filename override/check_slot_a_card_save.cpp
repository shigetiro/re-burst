// sonar-override: psov3 .text:0x801FD770 portability
// The system file keeps the card's serial number as the console laid the SDK's u64 in memory, big-endian
// (TAdSinglePlyChrSelectGC::reset_save_header writes it so, override/TAdSinglePlyChrSelectGC_reset_save_header.cpp).
// The console compares those bytes with its u64's, one at a time; on a little-endian host the u64's bytes are its
// other end, so the bytes are read back by value, big-endian, and the values compared: a file the console wrote on
// this card still matches it. Retired when the decomp compares the serial number by value (sl_load_be64 or a
// byte-index macro, pso-decomp-puns-e8000a1d.md). Everything else is the game's.
#include <sonar/endian.h>

s32 check_slot_a_card_save(void) {
    u64 serial_number;
    if (card_character_save_buffer == 0) return 0;
    if (TAdSinglePlyChrSelectGC::init_and_register(card_character_save_buffer) == 0) return 1;
    TAdPlayerLoadGC::reset_load_state(0, &serial_number);
    if (sl_load_be64(system_save_payload->serial_number) != serial_number) return 1;
    if (card_character_save_buffer->has_valid_slot() != 0) return 5;
    return 7;
}
