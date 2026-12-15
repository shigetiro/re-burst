// sonar-override: psov3 .text:0x80137B50 change
// Online split-screen: tear down companion TProtocol sessions cleanly when TLobby is destroyed.
#include "online_split.h"

TLobby::~TLobby() {
    online_split_on_lobby_shutdown();
    destroy_all_objects();
    protocol_instance = NULL;
    lobby_entered_flag = 0;
    room_change_pending = 0;
    pending_local_client_id = 0;
    pending_member_count = 0;
    deferred_player_setup_state = DEFERRED_SETUP_NONE;
    lobby_state = LOBBY_STATE_IDLE;
    join_state_flag = 1;
    date_seconds = 0;
    event_theme_id = LOBBY_EVENT_NONE;
    card_list_selected_index = 0;
    idle_timeout_active = 0;
    block_number = 0;
    lobby_number = 0;
    join_lobby_idle_timer = 0;
    lobby_block_high = 0;
    login_pending_flag = 1;
    connection_lost = 0;
    player_setup_pending = 0;
    lobby_selected_game_list_index = 0;
    join_lobby_controller = NULL;
    lobby_challenge_mode = 0;
}
