// sonar-override: psov3 .text:0x801A4C1C change
// Online split-screen: fan out periodic 0x1D keepalives across all companion seats alongside Seat 0.
#include "online_split.h"

void update_periodic_tick() {
    if ((lobby_state_flags & LOBBY_STATE_FLAG_KEEPALIVE) && ((actor_frame_tick % 900) == 0) &&
        (TLobby::protocol_instance != NULL)) {
        TLobby::protocol_instance->send_keepalive();
        online_split_send_keepalive_all();
    }
}
