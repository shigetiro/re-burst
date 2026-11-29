// SPDX-License-Identifier: GPL-3.0-or-later
// Where the game's players stand, for the run's line (adapter/preburst_port.c): the position of a slot of the game's
// player_slot_table (TObjPlayer.cpp), which the game sets as each player's object is made and clears as it goes. A test
// reads it to see that a script's walk moved the player (tests/city_test.cmake).
#include "preburst_seam.h"

#include "pso/player/TObjPlayer.h"

extern "C" int preburst_player_position(uint32_t slot, float* xyz) {
    const TObjPlayer* player = slot < 12 ? player_slot_table[slot] : nullptr;
    if (player == nullptr)
        return 0;
    xyz[0] = player->position.x;
    xyz[1] = player->position.y;
    xyz[2] = player->position.z;
    return 1;
}
