// sonar-override: psov3 .text:0x801BA8D4 change
// Online split-screen: when any peer sends 6x1F floor query, respond with 6x20 (and 6xAE in lobby) for ALL local
// seats on their respective sockets.
#include "online_split.h"

void handle_6x1F_set_player_floor(game_subcommand *subcommand) {
    G_SetPlayerFloor_6x1F *command = static_cast<G_SetPlayerFloor_6x1F *>(subcommand);
    G_SetPlayerFloor_6x1F m;
    G_SetAnimationState_6xAE anim;
    G_SetPosition_6x20 position;
    TObjPlayer *p;
    TObjPlayer *local;
    m.init();
    m = *command;
    m.bswap();
    if (validate_6x1F_set_player_floor(&m)) {
        p = get_player_by_client_id(m.header.client_id);
        if (p != NULL) {
            p->set_floor_index(get_floor_area(m.floor));
            p->set_floor(m.floor);
        }
        if (online_split_is_in_game()) {
            online_split_respond_6x1F_all(m.header.client_id);
            return;
        }
        local = get_local_player();
        if (local != NULL && (local == NULL || !local->is_remotely_controlled())) {
            position.init();
            position.header.client_id = local->get_entity_id();
            position.floor = local->get_floor();
            VecCopy(&position.pos, &local->position);
            position.angle_y = local->rotation.y;
            position.send();
            if (TFontSmallLobby::is_current_area_lobby()) {
                anim.init();
                anim.header.client_id = local->get_entity_id();
                anim.player_flags = local->get_state_flags();
                anim.animation_number = local->get_requested_action();
                anim.animation_timer = local->get_frame();
                anim.send_to(m.header.client_id);
            }
        }
    }
}
