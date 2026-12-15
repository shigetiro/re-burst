// sonar-override: psov3 .text:0x801FE538 change
// Online split-screen: copy all N local characters from their original chr_select_buffer_ptr_table slots back into
// their respective card_character_save_buffer slots (0..6) using OnlineSplitSeatMap instead of server client_ids.
#include "online_split.h"

void TAdSinglePlyChrSelectGC::copy_chr_slots_from_request() {
    s32 i;
    if (online_split_is_active()) {
        const int count = online_split_seat_count();
        for (int s = 0; s < count; ++s) {
            const int cslot = online_split_seat_to_card_slot(s);
            const int orig = online_split_seat_to_orig_slot(s);
            if (cslot >= 0 && cslot < 7 && orig >= 0 && orig < 4) {
                memcpy(&card_character_save_buffer->slots[cslot].chardata,
                       chr_select_buffer_ptr_table.char_data[orig],
                       sizeof(card_character_save_buffer->slots[cslot].chardata));
                memcpy(&card_character_save_buffer->slots[cslot].record, chr_select_buffer_ptr_table.records[orig],
                       sizeof(card_character_save_buffer->slots[cslot].record));
            }
        }
        return;
    }
    for (i = 0; i < ARRAY_COUNT(chr_select_request_buffer.card_slots); i++) {
        if (chr_select_request_buffer.card_slots[i] < 7 && chr_select_request_buffer.card_slots[i] >= 0) {
            memcpy(&card_character_save_buffer->slots[chr_select_request_buffer.card_slots[i]].chardata,
                   chr_select_buffer_ptr_table.char_data[chr_select_request_buffer.player_ids[i]],
                   sizeof(card_character_save_buffer->slots[chr_select_request_buffer.card_slots[i]].chardata));
            memcpy(&card_character_save_buffer->slots[chr_select_request_buffer.card_slots[i]].record,
                   chr_select_buffer_ptr_table.records[chr_select_request_buffer.player_ids[i]],
                   sizeof(card_character_save_buffer->slots[chr_select_request_buffer.card_slots[i]].record));
        }
    }
}
