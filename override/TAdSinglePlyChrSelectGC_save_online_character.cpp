// sonar-override: psov3 .text:0x80200C00 change
// Online split-screen: atomically capture and save all N local characters into card_character_save_buffer without
// wiping unequipped inventory or bank on online checkpoints/disconnects.
#include "online_split.h"

s32 TAdSinglePlyChrSelectGC::save_online_character(void) {
    CharacterFile *file;
    s32 obj;
    u8 *buf;
    if (TLobby::connection_lost == 1) {
        if (active_character_save_record != NULL) {
            active_character_save_record->save_count++;
            return active_character_save_record->save_count;
        }
        return 0;
    }
    if (selected_character_data != NULL && active_character_save_record != NULL && card_character_save_buffer != NULL) {
        stop_pad_rumble();
        character_save_card_slot = (s8)get_chr_select_state();
        if (TAdPlayerLoadGC::probe_card_slot(character_save_card_slot) != 1) {
            if (get_game_mode() == 1) {
                TLobby::disconnect_protocol();
            }
            return 0;
        }
        while (poll_memcard_result(character_save_card_slot) != 0) {
            if (TAdPlayerLoadGC::probe_card_slot(character_save_card_slot) != 1) {
                if (get_game_mode() == 1) {
                    TLobby::disconnect_protocol();
                }
                return 0;
            }
            render_frame();
            render_tick();
        }
        if (TAdPlayerLoadGC::find_card_file(character_save_card_slot, pso_character_card_filename.filename) !=
            MEMCARD_RESULT_OK) {
            if (get_game_mode() == 1) {
                TLobby::disconnect_protocol();
            }
            return 0;
        }
        obj = character_save_file_block_count << 13;
        buf = (u8 *)alloc(obj);
        memset(buf, 0, obj);
        while (start_memcard_read(character_save_card_slot, pso_character_card_filename.filename, buf,
                                  character_save_file_block_count) != 0) {
            if (TAdPlayerLoadGC::probe_card_slot(character_save_card_slot) != 1) {
                if (get_game_mode() == 1) {
                    TLobby::disconnect_protocol();
                }
                if (buf != 0) {
                    safe_free(buf);
                }
                return 0;
            }
            render_frame();
            render_tick();
        }
        while (poll_memcard_result(character_save_card_slot) != 0) {
            if (TAdPlayerLoadGC::probe_card_slot(character_save_card_slot) != 1) {
                if (get_game_mode() == 1) {
                    TLobby::disconnect_protocol();
                }
                if (buf != 0) {
                    safe_free(buf);
                }
                return 0;
            }
            render_frame();
            render_tick();
        }
        chr_select_serial_seeds[0] = chr_select_serial_seeds[1] = TAdEnterSerialAccessGC::get_serial_seed();
        file = new CharacterFile;
        memset(file, 0, sizeof(*file));
        memcpy(file, buf + sizeof(CardSaveHeader), sizeof(CharacterFile));
        decrypt_char_data(file);
        if (compare_save_headers(file->get_selected_record(), get_character_save_record(0xFFFF), file,
                                 get_instance()) != CARD_SAVE_CHECK_OK) {
            if (buf != 0) {
                safe_free(buf);
            }
            if (file != NULL) {
                delete file;
            }
            if (get_game_mode() == 1) {
                TLobby::disconnect_protocol();
            }
            return 0;
        }
        if (buf != 0) {
            safe_free(buf);
        }
        if (file != NULL) {
            delete file;
        }
        if (get_card_load_sequence_state() == CARD_LOAD_SEQUENCE_IDLE &&
            poll_memcard_result(character_save_card_slot) == 0) {
            if (online_split_is_active()) {
                setup_player_battle_ctrls();
                update_play_time();
                active_character_save_record->save_count++;
                increment_counter();
                const int orig0 = online_split_seat_to_orig_slot(0);
                if (orig0 >= 0 && orig0 < 4) {
                    CharacterSaveRecord *r0 = get_split_screen_character_save_record(orig0);
                    if (r0 != NULL) {
                        r0->save_count = active_character_save_record->save_count;
                    }
                }
                clear_flags(3);
                copy_chr_slots_from_request();
            } else {
                sync_char_select_state();
                char_select_check_stub();
                update_play_time();
                set_global_flags(1);
                active_character_save_record->save_count++;
                increment_counter();
                memcpy(card_character_save_buffer->get_selected_slot(), selected_character_data,
                       sizeof(*selected_character_data));
                memcpy(card_character_save_buffer->get_selected_record(), active_character_save_record,
                       sizeof(*active_character_save_record));
                if (get_game_mode() == 0) {
                    s32 i;
                    TPlyInventoryItem *p;
                    p = reinterpret_cast<TPlyCharData *>(card_character_save_buffer->get_selected_slot())
                            ->m_inventory.get_items();
                    for (i = 0; i < 30; i++) {
                        p->clear();
                        p++;
                    }
                    {
                        u8 *s = (u8 *)card_character_save_buffer->get_selected_slot();
                        *s = 0;
                    }
                    {
                        CharacterSaveRecord *q = card_character_save_buffer->get_selected_record();
                        memset(q->bank_items, 0, sizeof(q->bank_items));
                        q->bank_item_count = 0;
                        q->bank_meseta = 0;
                    }
                }
                *(s32 *)((u8 *)card_character_save_buffer->get_selected_slot() + 0x36C) = 0;
            }
            chr_select_serial_seeds[0] = chr_select_serial_seeds[1] = TAdEnterSerialAccessGC::get_serial_seed();
            encrypt_save_data(card_character_save_buffer);
            save_character_file(1);
            if (start_character_file_write() == 0) {
                card_load_sequence_state = CARD_LOAD_SEQUENCE_WAIT_CHARACTER_WRITE;
            }
        }
        return active_character_save_record->save_count;
    }
    return 0;
}
