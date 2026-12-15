// sonar-override: psov3 .text:0x801B1BA4 change
// Online split-screen: broadcast 6x23 visibility and arrival 6x20 position/floor for every local seat after floor
// loads so server item/area tracking and remote players stay synchronized for all local players.
#include "online_split.h"

void TObjPlayer::send_local_player_visible() {
    if (online_split_is_in_game()) {
        online_split_send_visibility_all(1);
        return;
    }
    G_SetPlayerVisible_6x23 cmd;
    TObjPlayer *p;
    cmd.init();
    p = get_local_player();
    if (p != NULL && (p == NULL || !p->is_remotely_controlled())) {
        cmd.header.client_id = p->get_entity_id();
        cmd.send();
    }
}
