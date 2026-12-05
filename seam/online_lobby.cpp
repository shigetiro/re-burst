// SPDX-License-Identifier: GPL-3.0-or-later
// Whether the game is in a server's lobby (preburst_seam.h, Online play), read from the statics TLobby's handler of
// the server's 67 sets (TLobby::handle_lobby_enter), for the port's report and the online test. It reads the game's
// data, so it links only with the game.
#include "preburst_seam.h"

#include "pso/network/TLobby.h"

extern "C" int32_t preburst_online_lobby(int32_t* lobby, int32_t* block) {
    const int32_t entered = TLobby::lobby_entered_flag != 0 ? 1 : 0;
    if (lobby != nullptr)
        *lobby = entered != 0 ? TLobby::lobby_number : 0;
    if (block != nullptr)
        *block = entered != 0 ? TLobby::block_number : 0;
    return entered;
}
