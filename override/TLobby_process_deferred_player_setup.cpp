// sonar-override: psov3 .text:0x80137928 change
// Online split-screen: drain per-companion deferred packets alongside Seat 0's deferred buffer after floor loads.
#include "online_split.h"

void TLobby::process_deferred_player_setup() {
    player_setup_pending = 0;
    switch (deferred_player_setup_state) {
    case 1:
    case DEFERRED_SETUP_LOBBY_PLAYERS:
        construct_lobby_players(lobby_join_entries, pending_member_count, pending_local_client_id,
                                designated_client_id);
        break;
    case 3:
    case DEFERRED_SETUP_MAKE_PLAYERS:
        make_players();
        break;
    case DEFERRED_SETUP_UPDATE_LOCATION:
        update_state_with_location();
        break;
    }
    if (protocol_instance != NULL) {
        protocol_instance->m_handle_pings_only = 0;
        drain_deferred_packets();
    }
    online_split_drain_companion_deferred();
    deferred_player_setup_state = DEFERRED_SETUP_NONE;
    pending_member_count = 0;
    pending_local_client_id = 0;
}
