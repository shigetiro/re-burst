// sonar-override: psov3 .text:0x801379C0 change
// Online split-screen: mirror m_handle_pings_only onto companion TProtocol instances during floor loads so
// companion non-ping packets queue cleanly in per-companion buffers.
#include "online_split.h"

void TLobby::reset_state_flags() {
    buffer_reset();
    protocol_instance->m_handle_pings_only = 1;
    online_split_set_companions_pings_only(1);
    player_setup_pending = 1;
    if (lobby_state == LOBBY_STATE_CONNECTION_LOST) {
        deferred_player_setup_state = DEFERRED_SETUP_UPDATE_LOCATION;
        lobby_state = LOBBY_STATE_DEFERRED_SETUP;
    }
    current_dialog_window = 0;
}
