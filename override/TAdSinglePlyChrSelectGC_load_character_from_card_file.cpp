// sonar-override: psov3 .text:0x801FF5E4 portability
// The load of a character file from the card, as the game's own, with is_challenge_task_running's u8 read as a u8. The
// unit declares the function as returning s32 (TAdSinglePlyChrSelectGC_CardSequence.cpp, before
// load_character_from_card) and compares the word with 1; its definition returns u8 (ChallengeTaskQuery.cpp). On the
// console the callee's 0 or 1 filled r3, so the word compared was the value; on the host a u8's return leaves the upper
// bits of its register as they were, and the word compared may be neither. The unit's declaration stands, so the call
// goes through the definition's own type. Found by GCC's LTO link (-Wlto-type-mismatch, tests/declarations.toml);
// retired when the unit includes ChallengeTaskQuery.h or declares the function as it is defined.
s32 TAdSinglePlyChrSelectGC::load_character_from_card(int card_file) {
    CharacterFile *file;
    s32 ret;
    u8 *buf;
    s32 t;
    s32 i;
    TPlyInventoryItem *p;
    u32 size;
    if (get_main_phase() == 0xE || (get_current_floor_area() == AREA_LOBBY && card_file != 1) ||
        TLobby::connection_lost == 1 || is_technique_ready() != 0 || reinterpret_cast<u8 (*)()>(is_challenge_task_running)() == 1) {
        return 0xFFFF0000;
    }
    stop_pad_rumble();
    ret = 0xFFFF0000;
    if (selected_character_data != 0 && active_character_save_record != NULL && card_character_save_buffer != 0) {
        character_save_card_slot = (s8)TAdSinglePlyChrSelectGC::get_chr_select_state();
        if (TAdPlayerLoadGC::probe_card_slot(character_save_card_slot) != 1) {
            if (TAdSinglePlyChrSelectGC::get_game_mode() == 1) {
                TLobby::disconnect_protocol();
            }
            return 0xFFFF0000;
        }
        while (poll_memcard_result(character_save_card_slot) != 0) {
            if (TAdPlayerLoadGC::probe_card_slot(character_save_card_slot) != 1) {
                if (TAdSinglePlyChrSelectGC::get_game_mode() == 1) {
                    TLobby::disconnect_protocol();
                }
                return 0xFFFF0000;
            }
            TAdSinglePlyChrSelectGC::render_frame();
            render_tick();
        }
        if (card_file != 1) {
            card_file = TAdPlayerLoadGC::find_card_file(character_save_card_slot, pso_character_card_filename.filename);
            if (card_file != 0) {
                if (TAdSinglePlyChrSelectGC::get_game_mode() == 1) {
                    TLobby::disconnect_protocol();
                }
                return card_file;
            }
            size = character_save_file_block_count << 13;
            buf = (u8 *)alloc(size);
            memset(buf, 0, size);
            while (start_memcard_read(character_save_card_slot, pso_character_card_filename.filename, buf, character_save_file_block_count) != 0) {
                if (TAdPlayerLoadGC::probe_card_slot(character_save_card_slot) != 1) {
                    if (buf != 0) {
                        safe_free(buf);
                    }
                    if (TAdSinglePlyChrSelectGC::get_game_mode() == 1) {
                        TLobby::disconnect_protocol();
                    }
                    return 0xFFFF0000;
                }
                TAdSinglePlyChrSelectGC::render_frame();
                render_tick();
            }
            while (poll_memcard_result(character_save_card_slot) != 0) {
                if (TAdPlayerLoadGC::probe_card_slot(character_save_card_slot) != 1) {
                    if (buf != 0) {
                        safe_free(buf);
                    }
                    if (TAdSinglePlyChrSelectGC::get_game_mode() == 1) {
                        TLobby::disconnect_protocol();
                    }
                    return 0xFFFF0000;
                }
                TAdSinglePlyChrSelectGC::render_frame();
                render_tick();
            }
            t = TAdEnterSerialAccessGC::get_serial_seed();
            chr_select_serial_seeds[1] = t;
            chr_select_serial_seeds[0] = t;
            file = new CharacterFile;
            memset(file, 0, 0x1156C);
            memcpy(file, buf + sizeof(CardSaveHeader), sizeof(CharacterFile));
            TAdSinglePlyChrSelectGC::decrypt_char_data(file);
            ret = TAdSinglePlyChrSelectGC::compare_save_headers(file->get_selected_record(), get_character_save_record(0xFFFF), file, TAdSinglePlyChrSelectGC::get_instance());
            if (ret != 7) {
                if (buf != 0) {
                    safe_free(buf);
                }
                if (file != NULL) {
                    delete file;
                }
                if (TAdSinglePlyChrSelectGC::get_game_mode() == 1) {
                    TLobby::disconnect_protocol();
                }
                return ret;
            }
            if (active_character_save_record->save_count != file->get_selected_record()->save_count) {
                if (buf != 0) {
                    safe_free(buf);
                }
                if (file != NULL) {
                    delete file;
                }
                if (TAdSinglePlyChrSelectGC::get_game_mode() == 1) {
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
        if (get_card_load_sequence_state() == 0 && (ret = poll_memcard_result(character_save_card_slot)) == 0) {
            sync_char_select_state();
            char_select_check_stub();
            TAdSinglePlyChrSelectGC::update_play_time();
            TAdSinglePlyChrSelectGC::increment_counter();
            switch (get_main_phase()) {
            case 0xF:
                TAdSinglePlyChrSelectGC::set_global_flags(1);
                memcpy(card_character_save_buffer->get_selected_slot(), selected_character_data, 0x41C);
                memcpy(card_character_save_buffer->get_selected_record(), active_character_save_record, 0x2370);
                if (TAdSinglePlyChrSelectGC::get_game_mode() == 0) {
                    p = reinterpret_cast<TPlyCharData *>(card_character_save_buffer->get_selected_slot())->m_inventory.get_items();
                    for (i = 0; i < 30; i++) {
                        p->clear();
                        p++;
                    }
                    *(u8 *)card_character_save_buffer->get_selected_slot() = 0;
                    memset(card_character_save_buffer->get_selected_record()->bank_items, 0, 0x12C0);
                    card_character_save_buffer->get_selected_record()->bank_item_count = 0;
                    card_character_save_buffer->get_selected_record()->bank_meseta = 0;
                }
                *(s32 *)((u8 *)card_character_save_buffer->get_selected_slot() + 0x36C) = 0;
                break;
            default:
                save_quest_story_flags();
                memcpy(card_character_save_buffer->get_selected_slot(), selected_character_data, 0x41C);
                memcpy(card_character_save_buffer->get_selected_record(), active_character_save_record, 0x2370);
                break;
            }
            t = TAdEnterSerialAccessGC::get_serial_seed();
            chr_select_serial_seeds[1] = t;
            chr_select_serial_seeds[0] = t;
            TAdSinglePlyChrSelectGC::encrypt_save_data(card_character_save_buffer);
            TAdSinglePlyChrSelectGC::save_character_file(1);
            while (start_character_file_write() != 0) {
                TAdSinglePlyChrSelectGC::run_save_load_sequence();
                if (TAdPlayerLoadGC::probe_card_slot(character_save_card_slot) != 1) {
                    if (TAdSinglePlyChrSelectGC::get_game_mode() == 1) {
                        TLobby::disconnect_protocol();
                    }
                    return 0xFFFF0000;
                }
                TAdSinglePlyChrSelectGC::render_frame();
                render_tick();
            }
            card_load_sequence_state = 6;
            while (get_card_load_sequence_state() != 0) {
                TAdSinglePlyChrSelectGC::run_save_load_sequence();
                if (TAdPlayerLoadGC::probe_card_slot(character_save_card_slot) != 1) {
                    if (TAdSinglePlyChrSelectGC::get_game_mode() == 1) {
                        TLobby::disconnect_protocol();
                    }
                    return 0xFFFF0000;
                }
                TAdSinglePlyChrSelectGC::render_frame();
                render_tick();
            }
            if (TAdPlayerLoadGC::get_load_result(0) == 0xFFFFFF81 || TAdPlayerLoadGC::get_load_result(0) == 0xFFFFFF83) {
                ret = 1;
            } else {
                ret = 7;
            }
        }
    }
    return ret;
}
