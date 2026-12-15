// sonar-override: psov3 .text:0x80134E30 change
// Online split-screen: fan out 0x98 character data upload across all companion seats alongside Seat 0 (removing every
// local seat cleanly from the game room before re-entering Lobby).
#include "online_split.h"

void TLobby::send_game_character() {
    TPlyChoiceSearchConfig choice_search_config;
    TBlockedSenders blocked_senders;
    char c[172];
    TPlyChallenge challenge;
    TPlyText<512> auto_reply;
    CharacterSaveRecord *card;
    if (online_split_is_in_game()) {
        TAdSinglePlyChrSelectGC::setup_player_battle_ctrls();
    }
    TAdSinglePlyChrSelectGC::init();
    card = get_character_save_record(0xFFFF);
    memset(&choice_search_config, 0, sizeof(choice_search_config));
    choice_search_config.disabled = is_choice_search_disabled(local_client_id) != 0 ? 1 : 0;
    copy_choice_search_selections(card->choice_search.entries, &choice_search_config);
    memset(c, 0, sizeof(c));
    strncpy(c, get_info_board_text(), sizeof(c));
    memset(&blocked_senders, 0, sizeof(blocked_senders));
    blocked_senders.collect_active_card_ids();
    memset(&auto_reply, 0, sizeof(auto_reply));
    if (get_flag_bit0() != 0) {
        auto_reply.header.flags = 1;
        strncpy(auto_reply.text, get_card_window_area(), sizeof(auto_reply.text));
    }
    memset(&challenge, 0, sizeof(challenge));
    challenge.challenge = card->challenge;
    challenge.battle_place_count_1 = card->online_battle.place_counts[0];
    challenge.battle_place_count_2 = card->online_battle.place_counts[1];
    challenge.battle_place_count_3 = card->online_battle.place_counts[2];
    challenge.battle_place_count_4 = card->online_battle.place_counts[3];
    challenge.battle_disconnect_count = card->online_battle.disconnect_count;
    challenge.battle_reserved_count_1 = card->online_battle.reserved_counts[0];
    challenge.battle_reserved_count_2 = card->online_battle.reserved_counts[1];
    challenge.battle_reserved_value_1 = card->online_battle.reserved_values[0];
    challenge.battle_reserved_value_2 = card->online_battle.reserved_values[1];
    protocol_instance->send_update_chara_data_v2(*TAdSinglePlyChrSelectGC::get_char_index(0xFFFF), challenge,
                                                 choice_search_config, blocked_senders, auto_reply, c);
    online_split_send_game_character_all();
}
