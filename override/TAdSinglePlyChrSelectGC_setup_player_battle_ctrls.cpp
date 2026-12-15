// sonar-override: psov3 .text:0x801FF4F0 change
// Online split-screen: capture ONLY local seats' TObjPlayer state into their original chr_select_buffer_ptr_table
// slots (never capturing remote players in slots 0..3) and keep Seat 0's single-player mirrors synchronized.
#include "online_split.h"

s32 TAdSinglePlyChrSelectGC::setup_player_battle_ctrls(void) {
    TPlyCharData *char_data;
    u32 i;
    CharacterSaveRecord *character_save_record;
    stop_pad_rumble();
    get_character_select_request_buffer();
    if (online_split_is_active()) {
        if (online_split_is_in_game()) {
            const int count = online_split_seat_count();
            for (int s = 0; s < count; ++s) {
                const int cid = online_split_seat_to_client(s);
                const int orig = online_split_seat_to_orig_slot(s);
                if (cid >= 0 && orig >= 0 && orig < 4) {
                    TObjPlayer *p = get_player_by_client_id(cid);
                    if (p != NULL && !p->is_remotely_controlled() && !is_technique_ready() &&
                        !is_challenge_quest_active()) {
                        char_data = get_char_table_entry(orig);
                        if (char_data != NULL) {
                            p->export_character_data(char_data);
                        }
                        character_save_record = get_split_screen_character_save_record(orig);
                        if (character_save_record != NULL) {
                            update_elapsed_time(character_save_record);
                            character_save_record->flags &= ~3;
                        }
                    }
                }
                clear_flags(3);
            }
        } else {
            const int orig0 = online_split_seat_to_orig_slot(0);
            if (orig0 >= 0 && orig0 < 4) {
                TObjPlayer *p0 = get_player_by_client_id(local_client_id);
                if (p0 != NULL && !p0->is_remotely_controlled() && !is_technique_ready() &&
                    !is_challenge_quest_active()) {
                    char_data = get_char_table_entry(orig0);
                    if (char_data != NULL) {
                        p0->export_character_data(char_data);
                    }
                    character_save_record = get_split_screen_character_save_record(orig0);
                    if (character_save_record != NULL) {
                        update_elapsed_time(character_save_record);
                        character_save_record->flags &= ~3;
                    }
                }
            }
            clear_flags(3);
        }
        const int orig0 = online_split_seat_to_orig_slot(0);
        if (orig0 >= 0 && orig0 < 4) {
            TPlyCharData *p0_chr = get_char_table_entry(orig0);
            CharacterSaveRecord *p0_rec = get_split_screen_character_save_record(orig0);
            if (p0_chr != NULL && selected_character_data != NULL) {
                *selected_character_data = *p0_chr;
            }
            if (p0_rec != NULL && active_character_save_record != NULL) {
                if (active_character_save_record->save_count > p0_rec->save_count) {
                    p0_rec->save_count = active_character_save_record->save_count;
                }
                *active_character_save_record = *p0_rec;
            }
        }
        return 0xFFFF0000;
    }
    i = 0;
    do {
        if (get_player_by_client_id(i) != NULL && !is_technique_ready() && !is_challenge_quest_active()) {
            char_data = get_char_index(i);
            if (char_data != NULL) {
                char_data->capture_client_player((u16)i);
            }
            character_save_record = get_character_save_record(i);
            if (character_save_record != 0) {
                update_elapsed_time(character_save_record);
            }
        }
        clear_flags(3);
        i += 1;
    } while (((s32)i) < 4);
    return 0xFFFF0000;
}
