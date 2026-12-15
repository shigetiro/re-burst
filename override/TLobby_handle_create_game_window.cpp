// sonar-override: psov3 .text:0x80138F24 change
// Online split-screen: record room name & password when P1 creates a room so companions locate and join it once P1's
// burst finishes.
#include "online_split.h"

void TLobby::handle_create_game_window() {
    const char *name;
    const char *password;
    u8 battle_mode;
    u8 difficulty;
    u8 challenge_mode;
    s32 episode;

    if (lobby_make_team_window != NULL) {
        if (lobby_make_team_window->is_registered()) {
            name = lobby_make_team_window->get_name();
            if (name != NULL) {
                password = lobby_make_team_window->get_password();
                battle_mode = (s8)lobby_make_team_window->read_mode() == GAME_PLAY_MODE_BATTLE;
                difficulty = lobby_make_team_window->get_difficulty();
                challenge_mode = (s8)lobby_make_team_window->get_mode() == GAME_PLAY_MODE_CHALLENGE;
                episode = lobby_make_team_window->get_kind();
                online_split_on_p1_create_room(name, password);
                protocol_instance->send_create_game(name, password, difficulty, battle_mode, challenge_mode, episode);
                destroy_lobby_ui();
                return;
            }
            close_all_windows();
            return;
        }
        if (lobby_make_team_window->is_closed()) {
            close_all_windows();
        }
    }
}
