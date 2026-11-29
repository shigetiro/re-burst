// sonar-override: psov3 .text:0x801FF464 portability
// The selection's init, as the game's own, with is_challenge_task_running's u8 read as a u8. The unit declares the
// function as returning s32 (TAdSinglePlyChrSelectGC_CardSequence.cpp, before load_character_from_card) and compares
// the word with 1; its definition returns u8 (ChallengeTaskQuery.cpp). On the console the callee's 0 or 1 filled r3, so
// the word compared was the value; on the host a u8's return leaves the upper bits of its register as they were, and
// the word compared may be neither. The unit's declaration stands, so the call goes through the definition's own type.
// Found by GCC's LTO link (-Wlto-type-mismatch, tests/declarations.toml); retired when the unit includes
// ChallengeTaskQuery.h or declares the function as it is defined.
s32 TAdSinglePlyChrSelectGC::init(void) {
    stop_pad_rumble();
    if ((selected_character_data != NULL) && (active_character_save_record != NULL) && (card_character_save_buffer != 0)) {
        if ((get_player_by_client_id(local_client_id) != NULL) && (is_technique_ready() == 0) && (reinterpret_cast<u8 (*)()>(is_challenge_task_running)() != 1)) {
            init_battle_selection();
            char_select_check_stub();
        }
        TAdSinglePlyChrSelectGC::clear_flags(3);
        TAdSinglePlyChrSelectGC::update_play_time();
        save_quest_story_flags();
        TAdSinglePlyChrSelectGC::prepare_save_data();
    }
    return 0xFFFF0000;
}
