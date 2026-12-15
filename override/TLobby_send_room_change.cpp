// sonar-override: psov3 .text:0x80137E60 change
// Online split-screen: mirror Lobby changes and return-to-lobby 0x84 across all companion seats.
#include "online_split.h"

void TLobby::send_room_change(int idx) {
    room_change_pending = 1;
    init_player_window_effect();
    protocol_instance->send_room_change(idx);
    online_split_on_p1_room_change(idx);
    lobby_state = LOBBY_STATE_ROOM_CHANGE;
}
