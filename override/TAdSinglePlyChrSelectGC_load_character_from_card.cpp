// sonar-override: psov3 .text:0x801FF5E4 change
// Online split-screen: save all N local characters cleanly via setup_player_battle_ctrls() +
// copy_chr_slots_from_request() without running the single-player anti-duplication inventory/bank wipe.
#include "online_split.h"

s32 TAdSinglePlyChrSelectGC::load_character_from_card(int card_file) {
    CharacterFile *file;
    s32 ret;
    u8 *buf;
    s32 t;
    s32 i;
    TPlyInventoryItem *p;
    u32 size;
    if (get_main_phase() == MAIN_PHASE_OFFLINE_GAME || (get_current_floor_area() == AREA_LOBBY && card_file != 1) ||
        TLobby::connection_lost == 1 || is_technique_ready() || is_challenge_task_running() == 1) {
        return 0xFFFF0000;
    }
    stop_pad_rumble();
    ret = 0xFFFF0000;
    if (selected_character_data != 0 && active_character_save_record != NULL && card_character_save_buffer != 0) {
        character_save_card_slot = (s8)get_chr_select_state();
        if (TAdPlayerLoadGC::probe_card_slot(character_save_card_slot) != 1) {
            if (get_game_mode() == 1) {
                TLobby::disconnect_protocol();
            }
            return 0xFFFF0000;
        }
        while (poll_memcard_result(character_save_card_slot) != 0) {
            if (TAdPlayerLoadGC::probe_card_slot(character_save_card_slot) != 1) {
                if (get_game_mode() == 1) {
                    TLobby::disconnect_protocol();
                }
                return 0xFFFF0000;
            }
            render_frame();
            render_tick();
        }
        if (card_file != 1) {
            card_file = TAdPlayerLoadGC::find_card_file(character_save_card_slot, pso_character_card_filename.filename);
            if (card_file != 0) {
                if (get_game_mode() == 1) {
                    TLobby::disconnect_protocol();
                }
                return card_file;
            }
            size = character_save_file_block_count << 13;
            buf = (u8 *)alloc(size);
            memset(buf, 0, size);
            while (start_memcard_read(character_save_card_slot, pso_character_card_filename.filename, buf,
                                      character_save_file_block_count) != 0) {
                if (TAdPlayerLoadGC::probe_card_slot(character_save_card_slot) != 1) {
                    if (buf != 0) {
                        safe_free(buf);
                    }
                    if (get_game_mode() == 1) {
                        TLobby::disconnect_protocol();
                    }
                    return 0xFFFF0000;
                }
                render_frame();
                render_tick();
            }
            while (poll_memcard_result(character_save_card_slot) != 0) {
                if (TAdPlayerLoadGC::probe_card_slot(character_save_card_slot) != 1) {
                    if (buf != 0) {
                        safe_free(buf);
                    }
                    if (get_game_mode() == 1) {
                        TLobby::disconnect_protocol();
                    }
                    return 0xFFFF0000;
                }
                render_frame();
                render_tick();
            }
            t = TAdEnterSerialAccessGC::get_serial_seed();
            chr_select_serial_seeds[1] = t;
            chr_select_serial_seeds[0] = t;
            file = new CharacterFile;
            memset(file, 0, sizeof(*file));
            memcpy(file, buf + sizeof(CardSaveHeader), sizeof(CharacterFile));
            decrypt_char_data(file);
            ret = compare_save_headers(file->get_selected_record(), get_character_save_record(0xFFFF), file,
                                       get_instance());
            if (ret != CARD_SAVE_CHECK_OK) {
                if (buf != 0) {
                    safe_free(buf);
                }
                if (file != NULL) {
                    delete file;
                }
                if (get_game_mode() == 1) {
                    TLobby::disconnect_protocol();
                }
                return ret;
            }
            if (!online_split_is_active() &&
                active_character_save_record->save_count != file->get_selected_record()->save_count) {
                if (buf != 0) {
                    safe_free(buf);
                }
                if (file != NULL) {
                    delete file;
                }
                if (get_game_mode() == 1) {
                    TLobby::disconnect_protocol();
                }
                return 2;
            }
            if (buf != 0) {
                safe_free(buf);
            }
            if (file != NULL) {
                delete file;
            }
        }
        if (get_card_load_sequence_state() == CARD_LOAD_SEQUENCE_IDLE &&
            (ret = poll_memcard_result(character_save_card_slot)) == 0) {
            if (online_split_is_active()) {
                setup_player_battle_ctrls();
                update_play_time();
                increment_counter();
                const int orig0 = online_split_seat_to_orig_slot(0);
                if (orig0 >= 0 && orig0 < 4) {
                    CharacterSaveRecord *r0 = get_split_screen_character_save_record(orig0);
                    if (r0 != NULL && active_character_save_record != NULL) {
                        r0->save_count = active_character_save_record->save_count;
                    }
                }
                clear_flags(3);
                copy_chr_slots_from_request();
            } else {
                sync_char_select_state();
                char_select_check_stub();
                update_play_time();
                increment_counter();
                switch (get_main_phase()) {
                case MAIN_PHASE_ONLINE:
                    set_global_flags(1);
                    memcpy(card_character_save_buffer->get_selected_slot(), selected_character_data,
                           sizeof(*selected_character_data));
                    memcpy(card_character_save_buffer->get_selected_record(), active_character_save_record,
                           sizeof(*active_character_save_record));
                    if (get_game_mode() == 0) {
                        p = reinterpret_cast<TPlyCharData *>(card_character_save_buffer->get_selected_slot())
                                ->m_inventory.get_items();
                        for (i = 0; i < 30; i++) {
                            p->clear();
                            p++;
                        }
                        *(u8 *)card_character_save_buffer->get_selected_slot() = 0;
                        memset(card_character_save_buffer->get_selected_record()->bank_items, 0,
                               sizeof(card_character_save_buffer->get_selected_record()->bank_items));
                        card_character_save_buffer->get_selected_record()->bank_item_count = 0;
                        card_character_save_buffer->get_selected_record()->bank_meseta = 0;
                    }
                    *(s32 *)((u8 *)card_character_save_buffer->get_selected_slot() + 0x36C) = 0;
                    break;
                default:
                    save_quest_story_flags();
                    memcpy(card_character_save_buffer->get_selected_slot(), selected_character_data,
                           sizeof(*selected_character_data));
                    memcpy(card_character_save_buffer->get_selected_record(), active_character_save_record,
                           sizeof(*active_character_save_record));
                    break;
                }
            }
            t = TAdEnterSerialAccessGC::get_serial_seed();
            chr_select_serial_seeds[1] = t;
            chr_select_serial_seeds[0] = t;
            encrypt_save_data(card_character_save_buffer);
            save_character_file(1);
            while (start_character_file_write() != 0) {
                run_save_load_sequence();
                if (TAdPlayerLoadGC::probe_card_slot(character_save_card_slot) != 1) {
                    if (get_game_mode() == 1) {
                        TLobby::disconnect_protocol();
                    }
                    return 0xFFFF0000;
                }
                render_frame();
                render_tick();
            }
            card_load_sequence_state = CARD_LOAD_SEQUENCE_WAIT_CHARACTER_WRITE;
            while (get_card_load_sequence_state() != CARD_LOAD_SEQUENCE_IDLE) {
                run_save_load_sequence();
                if (TAdPlayerLoadGC::probe_card_slot(character_save_card_slot) != 1) {
                    if (get_game_mode() == 1) {
                        TLobby::disconnect_protocol();
                    }
                    return 0xFFFF0000;
                }
                render_frame();
                render_tick();
            }
            if (TAdPlayerLoadGC::get_load_result(0) == (u32)MEMCARD_RESULT_DAMAGED ||
                TAdPlayerLoadGC::get_load_result(0) == (u32)MEMCARD_RESULT_UNSUPPORTED_DEVICE) {
                ret = 1;
            } else {
                ret = 7;
            }
        }
    }
    return ret;
}
