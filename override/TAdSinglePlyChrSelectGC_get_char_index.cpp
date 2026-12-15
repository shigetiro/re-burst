// sonar-override: psov3 .text:0x802029E8 change
// Online split-screen: resolve TPlyCharData by mapping server client_id -> local seat -> original char-select slot
// (0..3) so arbitrary server slots read their own character buffer.
#include "online_split.h"

TPlyCharData *TAdSinglePlyChrSelectGC::get_char_index(unsigned int index) {
    if (online_split_is_active()) {
        int seat = 0;
        if (index != 0xFFFF) {
            seat = online_split_client_to_seat((int)index);
            if (seat < 0) {
                seat = 0;
            }
        }
        const int orig = online_split_seat_to_orig_slot(seat);
        if (orig >= 0 && orig < 4) {
            return get_char_table_entry(orig);
        }
    }
    if (is_split_screen()) {
        if (index == 0xFFFF) {
            return get_char_table_entry(0);
        }
        return get_char_table_entry(index);
    }
    return selected_character_data;
}
