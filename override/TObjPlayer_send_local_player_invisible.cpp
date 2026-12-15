// sonar-override: psov3 .text:0x801B1C8C change
// Online split-screen: broadcast 6x22 invisibility for every local seat before tearing down a floor on transition.
#include "online_split.h"

void TObjPlayer::send_local_player_invisible() {
    if (online_split_is_in_game()) {
        online_split_send_visibility_all(0);
        return;
    }
    G_SetPlayerInvisible_6x22 cmd;
    TObjPlayer *p;
    cmd.init();
    p = get_local_player();
    if (p != NULL && (p == NULL || !p->is_remotely_controlled())) {
        cmd.header.client_id = p->get_entity_id();
        cmd.send();
    }
}
