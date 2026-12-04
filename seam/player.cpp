// SPDX-License-Identifier: GPL-3.0-or-later
// Where the game's players stand, for the run's line (adapter/preburst_port.c): the position of a slot of the game's
// player_slot_table (TObjPlayer.cpp), which the game sets as each player's object is made and clears as it goes. A test
// reads it to see that a script's walk moved the player (tests/city_test.cmake). What the player has, its HP, TP,
// meseta and inventory, for the run's items line, which a test reads to see that a fight, a pickup or an item's use
// changed them (tests/forest_test.cmake). The game's state a run with --state-trace writes each tick, in the
// console's words, to compare with the console's (preburst_state_trace_line). And the draw distance's answer of the
// talk objects' test of a player within 70 (preburst_distance_talk_active), the player's distance being the test's.
#include "preburst_seam.h"

#include <stdio.h>
#include <string.h>

#include <dolphin/pad.h>

#include "pso/object/base/CollisionActorLookup.h"
#include "pso/object/base/TObjChara.h"
#include "pso/player/LocalClientId.h"
#include "pso/player/PlayerStats.h"
#include "pso/player/TObjPlayer.h"
#include "pso/player/TPlyInventory.h"
#include "pso/player/TPlyItem.h"
#include "pso/quest/TOQuestTalkBase.h"
#include "pso/quest/QuestStoryFlags.h"
#include "pso/system/MainPhaseState.h"
#include "pso/system/scene/TScene.h"

// The game's pads as its read_pads leaves them (ChunkMaterialState.cpp), declared there alone.
extern PADStatus pad_status[4];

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

namespace {

// A trace line: its columns' names or values, a tab apart.
class TraceLine {
  public:
    TraceLine(char* out, uint32_t size, int header) : out_(out), size_(size), header_(header) {
        if (size_ > 0)
            out_[0] = '\0';
    }
    // A column: its name, or its value in hex, or "-" when it has none.
    void put(const char* name, bool known, uint32_t value) {
        char text[64];
        if (header_)
            snprintf(text, sizeof text, "%s", name);
        else if (known)
            snprintf(text, sizeof text, "%x", value);
        else
            snprintf(text, sizeof text, "-");
        add(text);
    }
    // Column `name` followed by a number, as e3_hp.
    void put(const char* prefix, uint32_t index, const char* suffix, bool known, uint32_t value) {
        char name[32];
        snprintf(name, sizeof name, "%s%u%s", prefix, index, suffix);
        put(name, known, value);
    }
    void end() { append("\n"); }

  private:
    void add(const char* text) {
        if (used_ > 0)
            append("\t");
        append(text);
    }
    void append(const char* text) {
        const size_t length = strlen(text);
        if (used_ + length + 1 > size_)
            return;
        memcpy(out_ + used_, text, length + 1);
        used_ += length;
    }

    char* out_;
    uint32_t size_;
    int header_;
    size_t used_ = 0;
};

uint32_t float_bits(float value) {
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    return bits;
}

} // namespace

extern "C" int32_t preburst_state_trace_line(char* out, uint32_t size, int header) {
    TraceLine line(out, size, header);
    line.put("tick", true, static_cast<uint32_t>(actor_frame_tick));
    line.put("phase", true, static_cast<uint32_t>(main_phase_state.cur));
    line.put("floor", true, static_cast<uint32_t>(current_floor_index));
    // PADStatus's words 0 and 1 as the console's memory holds them.
    const PADStatus& pad = pad_status[0];
    line.put("pad", true,
             static_cast<uint32_t>(pad.button) << 16 | static_cast<uint32_t>(static_cast<uint8_t>(pad.stickX)) << 8 |
                 static_cast<uint8_t>(pad.stickY));
    line.put("pad_c", true,
             static_cast<uint32_t>(static_cast<uint8_t>(pad.substickX)) << 24 |
                 static_cast<uint32_t>(static_cast<uint8_t>(pad.substickY)) << 16 |
                 static_cast<uint32_t>(pad.triggerLeft) << 8 | pad.triggerRight);
    // MSL's rand: the console's word is the low half of the host's unsigned long.
    line.put("rand", true, static_cast<uint32_t>(*preburst_rand_state()));
    line.put("entities", true, static_cast<uint32_t>(entity_table_count));
    line.put("players", true, static_cast<uint32_t>(registered_player_count));
    line.put("enemies", true, static_cast<uint32_t>(registered_enemy_count));

    // The first player's slot.
    const TObjPlayer* player = player_slot_table[0];
    const bool here = player != nullptr;
    const player_stats* stats = here ? player->stat_block : nullptr;
    const TPlyItem* items = here ? player->inventory_objects : nullptr;
    line.put("p_x", here, here ? float_bits(player->position.x) : 0);
    line.put("p_y", here, here ? float_bits(player->position.y) : 0);
    line.put("p_z", here, here ? float_bits(player->position.z) : 0);
    line.put("p_dir", here, here ? static_cast<uint32_t>(player->rotation.y) : 0);
    line.put("p_mode", here, here ? static_cast<uint16_t>(player->mode) : 0);
    line.put("p_hp", here, here ? static_cast<uint16_t>(player->hp) : 0);
    line.put("p_hpmax", here, here ? static_cast<uint16_t>(player->hpmax) : 0);
    line.put("p_tp", here, here ? static_cast<uint16_t>(player->tp) : 0);
    line.put("p_level", stats != nullptr, stats != nullptr ? static_cast<uint32_t>(stats->level) : 0);
    line.put("p_exp", stats != nullptr, stats != nullptr ? static_cast<uint32_t>(stats->exp) : 0);
    line.put("p_meseta", stats != nullptr, stats != nullptr ? static_cast<uint32_t>(stats->meseta) : 0);
    line.put("p_items", items != nullptr, items != nullptr ? static_cast<uint16_t>(items->item_count) : 0);

    // The object table's first slots, players first, then enemies: each one's id; a player's or an enemy's HP and its
    // kind, the four characters of its class name from the 11th (a name shorter than 13 has none that the console's
    // bytes past its end would match).
    for (uint32_t i = 0; i < 16; i++) {
        const TObjCollidable* entity = static_cast<int32_t>(i) < entity_table_count ? entity_table[i] : nullptr;
        const bool chara = entity != nullptr && entity->entity_id < 0x4000;
        const char* name = chara ? entity->m_name : nullptr;
        const bool named = name != nullptr && strlen(name) >= 13;
        uint32_t kind = 0;
        if (named)
            kind = static_cast<uint32_t>(static_cast<uint8_t>(name[10])) << 24 |
                   static_cast<uint32_t>(static_cast<uint8_t>(name[11])) << 16 |
                   static_cast<uint32_t>(static_cast<uint8_t>(name[12])) << 8 | static_cast<uint8_t>(name[13]);
        line.put("e", i, "_id", entity != nullptr, entity != nullptr ? entity->entity_id : 0);
        line.put("e", i, "_kind", named, kind);
        line.put("e", i, "_hp", chara, chara ? static_cast<uint16_t>(static_cast<const TObjChara*>(entity)->hp) : 0);
    }

    // The quest flags of the first difficulty, a word of four a column, as the console's memory holds them.
    for (uint32_t i = 0; i < 32; i++) {
        const uint8_t* flags = &quest_story_flags_by_difficulty[0][i * 4];
        line.put("q", i, "", true,
                 static_cast<uint32_t>(flags[0]) << 24 | static_cast<uint32_t>(flags[1]) << 16 |
                     static_cast<uint32_t>(flags[2]) << 8 | flags[3]);
    }
    line.end();
    return header ? 0 : actor_frame_tick;
}

extern "C" int32_t preburst_distance_talk_active(void* talk) {
    auto* object = static_cast<TOQuestTalkBase*>(talk);
    if (object->active == 1 || object->activation != 1 || object->object_state != 0)
        return object->active;
    // The game's update_active_state, at the drawing's reach: a player within 70 across the ground times the factor.
    const float factor = preburst_distance_factor(&object->active);
    if (factor == 1.0f || object->is_any_player_within_radius_xz(4900.0f * factor * factor) == 0)
        return object->active;
    preburst_distance_differs();
    return 1;
}
