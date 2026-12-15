// sonar-override: psov3 .text:0x80137E60 change
// Online split-screen: guard visual lobby 12-player capacity before switching lobbies and mirror 0x84 across seats.
#include "online_split.h"

void TLobby::send_room_change(int idx) {
    char cap_err[192];
    cap_err[0] = '\0';
    if (!online_split_check_lobby_capacity(idx, cap_err, sizeof(cap_err))) {
        init_player_window_effect();
        handle_error(cap_err);
        return;
    }
    room_change_pending = 1;
    init_player_window_effect();
    protocol_instance->send_room_change(idx);
    online_split_on_p1_room_change(idx);
    lobby_state = LOBBY_STATE_ROOM_CHANGE;
}
