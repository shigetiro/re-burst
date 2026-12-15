// sonar-override: psov3 .text:0x80136C94 change
// Online split-screen: bind Seat 0's server-assigned client_id in OnlineSplitSeatMap on 0x64 join game.
#include "online_split.h"

void TLobby::handle_game_join(TPlyJoinGame &join_data) {
    PlayerGuildCardTag tag;
    TObjPlayer *p;
    s32 i;
    s32 j;
    memcpy(game_join_player_records, join_data.lobby_data, sizeof(game_join_player_records));
    bswap_32(&game_join_player_records[0].ip_addr);
    bswap_32(&game_join_player_records[1].ip_addr);
    bswap_32(&game_join_player_records[2].ip_addr);
    bswap_32(&game_join_player_records[3].ip_addr);
    destroy_all_objects();
    lobby_debug_printf_stub(lobby_debug_game_start_format, join_data.client_id);
    local_client_id = join_data.client_id;
    online_split_on_p1_game_join(&join_data);
    designated_client_id = join_data.leader_id;
    join_state_flag = join_data.disable_udp;
    set_player_count(join_data.battle_mode);
    lobby_challenge_mode = join_data.challenge_mode;
    game_difficulty_selection = join_data.difficulty;
    event_theme_id = join_data.event;
    set_area_random_seed(join_data.rare_seed);
    leader_selection.set_section_id(join_data.section_id);
    // The join packet numbers episodes from 1 (2 = episode 2).
    if ((s32)join_data.episode == 2) {
        request_story_episode(EPISODE_2);
    } else {
        request_story_episode(EPISODE_1);
    }
    set_item_drop_server_seed(join_data.rare_seed);
    for (i = 0; i < CLIENT_SLOT_COUNT; i++) {
        p = get_player_by_client_id(i);
        if (p != NULL) {
            delete p;
            lobby_debug_printf_stub(lobby_debug_delete_player_format, i);
        }
    }
    for (j = 0; j < ARRAY_COUNT(game_join_pending_clients); j++) {
        game_join_pending_clients[j] = 0;
    }
    clear_enabled_main_warps();
    deferred_player_setup_state = DEFERRED_SETUP_MAKE_PLAYERS;
    floor_transition_state.set_next_floor(0, 0);
    set_flag_and_update();
    request_area_change();
}
