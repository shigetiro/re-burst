// sonar-override: psov3 .text:0x801354AC change
// Online split-screen: guard 6x70 player sync with online_split_is_local_client so local siblings are never
// overwritten by remote clones, and skip UDP socket creation when online split-screen forces TCP relay.
#include "online_split.h"

void handle_6x70_sync_player_disp_and_inventory(game_subcommand *subcommand) {
    PlayerSyncPacket *pkt = static_cast<PlayerSyncPacket *>(subcommand);
    TObjPlayer *plr;
    PlayerSyncRecord *disp;
    TObjPlayer *p;
    if (lobby_floor_reload_pending == 0 &&
        (TLobby::lobby_state == LOBBY_STATE_UI_DESTROYED || TLobby::lobby_state == LOBBY_STATE_BURST_DONE)) {
        disp = &pkt->record;
        TLobby::bswap_player_data(disp);
        if (!online_split_is_local_client(disp->client_id)) {
            p = get_player_by_client_id(disp->client_id);
            if (p != NULL) {
                delete p;
            }
            plr = create_remote_player_object(disp);
            strncpy(lobby_player_names[plr->get_entity_id()], plr->get_name(), sizeof(lobby_player_names[0]));
            if (!online_split_is_active()) {
                TLobby::open_udp_socket_for_player(disp->client_id);
            }
            lobby_debug_printf_stub(lobby_debug_create_player_format, plr->get_entity_id());
        }
    }
}
