// SPDX-License-Identifier: GPL-3.0-or-later
// Where the game's players stand, for the run's line (adapter/preburst_port.c): the position of a slot of the game's
// player_slot_table (TObjPlayer.cpp), which the game sets as each player's object is made and clears as it goes. A test
// reads it to see that a script's walk moved the player (tests/city_test.cmake). What the player has, its HP, TP,
// meseta and inventory, for the run's items line, which a test reads to see that a fight, a pickup or an item's use
// changed them (tests/forest_test.cmake).
#include "preburst_seam.h"

#include <string.h>

#include "pso/player/PlayerStats.h"
#include "pso/player/TObjPlayer.h"
#include "pso/player/TPlyInventory.h"
#include "pso/system/scene/TScene.h"

extern "C" int preburst_player_position(uint32_t slot, float* xyz) {
    const TObjPlayer* player = slot < 12 ? player_slot_table[slot] : nullptr;
    if (player == nullptr)
        return 0;
    xyz[0] = player->position.x;
    xyz[1] = player->position.y;
    xyz[2] = player->position.z;
    return 1;
}

extern "C" int preburst_player_state_get(uint32_t slot, preburst_player_state* state) {
    TObjPlayer* player = slot < 12 ? player_slot_table[slot] : nullptr;
    TPlyInventoryItem records[30];
    if (player == nullptr)
        return 0;
    memset(state, 0, sizeof *state);
    state->floor = current_floor_index;
    state->hp = player->hp;
    state->hp_max = player->hpmax;
    state->tp = player->tp;
    state->tp_max = player->tpmax;
    if (player->stat_block != nullptr) {
        state->level = player->stat_block->level;
        state->exp = player->stat_block->exp;
        state->meseta = player->stat_block->meseta;
    }
    const int32_t count = player->query_state_if_present(records);
    for (int32_t i = 0; i < count && i < 30; i++) {
        preburst_player_item* item = &state->items[i];
        memcpy(item->data1, records[i].m_data.data1.data_u8, sizeof item->data1);
        item->id = records[i].m_data.id;
        item->data2 = records[i].m_data.data2.data_u32;
        item->flags = records[i].m_flags;
        state->item_count++;
    }
    return 1;
}
