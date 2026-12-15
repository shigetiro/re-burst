// sonar-override: psov3 .text:0x801E45D0 change
// Online split-screen: force TCP relay path through send_subcommand when online split-screen is active.
#include "online_split.h"

void broadcast_subcommand(void *cmd) {
    TObject *client;
    game_subcommand *subcommand = static_cast<game_subcommand *>(cmd);

    if ((s32)TLobby::join_state_flag == 1 || online_split_is_active()) {
        send_subcommand(subcommand);
        return;
    }
    if (game_protocol_instance != NULL) {
        client = game_protocol_instance->m_down;
        while (client != NULL) {
            append_command_to_batch_buffer((TPacket *)client, cmd);
            client = client->m_next;
        }
    }
    dispatching_own_subcommand = 1;
    dispatch_6x_subcommand(subcommand);
    dispatching_own_subcommand = 0;
}
