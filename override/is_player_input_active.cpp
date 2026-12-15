// sonar-override: psov3 .text:0x8024A0DC change
// Online split-screen (12-slot-safe): map local server client_ids (0..11) to their bound local controller port via
// OnlineSplitSeatMap and guard remote slots so remote players never read local controller ports.
#include "online_split.h"
#include "pso/system/GameModeQueries.h"

s32 is_player_input_active(s32 client) {
    if (client < 0 || client >= CLIENT_SLOT_COUNT) {
        return 0;
    }
    if (TAdMultiChgGameModeGC::is_input_phase_active()) {
        return client < 4 ? get_multiplayer_controller_active_index(client) : 0;
    }
    if (online_split_is_in_game()) {
        const int seat = online_split_client_to_seat(client);
        if (seat >= 0) {
            return online_split_seat_to_pad(seat);
        }
        return 0;
    }
    if (client >= 4) {
        if (is_online() && client == local_client_id) {
            TObjPlayer *player = get_player_by_client_id(client);
            if (player != NULL && !player->is_remotely_controlled()) {
                return player->get_controller_port();
            }
        }
        return 0;
    }
    TObjPlayer *player = get_player_by_client_id(client);
    if (player == NULL || player->is_remotely_controlled()) {
        return 0;
    }
    return player->get_controller_port();
}
