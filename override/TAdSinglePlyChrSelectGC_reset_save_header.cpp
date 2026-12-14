// sonar-override: psov3 .text:0x802012AC portability
// The system file keeps the card's serial number as the console lays the SDK's u64 in memory, big-endian: the console
// moves the u64's bytes into the file, which on a little-endian host would be its other end. The value is stored
// big-endian instead, so the file's bytes are the console's and check_slot_a_card_save and check_slot_b_card_save
// read them back by value (override/check_slot_a_card_save.cpp). Retired when the decomp stores the serial number by
// value (sl_store_be64 or a byte-index macro, pso-decomp-puns-e8000a1d.md). Everything else is the game's.
#include <sonar/endian.h>

void TAdSinglePlyChrSelectGC::reset_save_header() {
    DateStamp now;
    u64 serial_number;
    memset(system_save_payload, 0, sizeof(*system_save_payload));
    system_save_payload->music_stream_gain = -50;
    system_save_payload->cue_stream_gain = 0;
    system_save_payload->language = TLanguage::get_default_language();
    system_save_payload->clock_offset_frames = default_clock_offset_frames();
    system_save_payload->udp_option = 0;
    system_save_payload->surround_sound = 0;
    TAdPlayerLoadGC::reset_load_state(0, &serial_number);
    sl_store_be64(system_save_payload->serial_number, serial_number);
    getDateStamp(&now);
    DateToSeconds(&now, (int *)&system_save_payload->serial_seed);
}
