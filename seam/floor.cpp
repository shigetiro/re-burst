// SPDX-License-Identifier: GPL-3.0-or-later
// The floor a test starts on (adapter/preburst_port.c, --start-floor), and the floor the game stands on, for the run's
// line. A headless run cannot walk a new character to the Caves, so the port asks the game for the floor the way the
// game's own warps ask: every floor change of the offline game is FloorTransition::set_next_floor with the floor and
// the map variant the game drew for it, then mark_area_change_pending, which the offline game's next frame answers with
// run_offline_area_transfer (OfflineGameScene.cpp), the teleporter's load. The quest VM's go_floor opcode
// (qst_op_go_floor, QuestOpcodeHandlers.cpp), which takes a quest's player to any floor of the episode, is those two
// and the two warp messages for the party, send_inter_level_warp_all and send_6x21_inter_level_warp;
// preburst_floor_poll runs the same four, once. With no floor asked for it does nothing, so the game is the game.
//
// The rooms' pass (--rooms) then takes the player through the floor, for a run under the sanitizer that is to meet what
// each room holds. It asks the game for each place as a quest does: the p_setpos opcode's two calls put the player
// there (qst_op_p_setpos: send_6x24_teleport_player, then reset_cameras_to_actor), the set_slot_invincible opcode's
// call keeps a new character alive among a late floor's enemies (update_player_field), and the unhide_obj and
// unhide_ene opcodes' calls make the rows of a room's wave that no event of the floor made by itself
// (unhide_room_set_objects, unhide_enemies_at). The places are the game's own data, read once the floor has settled:
// the floor's object rows and enemy rows, which the set manager has put in the world by then, and the scene's rooms.
// Nothing of it is a floor's script, and nothing runs unless the pass was asked for.
#include "preburst_seam.h"

#include "pso/camera/TCameraCtrl.h"
#include "pso/map/FloorArea.h"
#include "pso/map/FloorMapSelection.h"
#include "pso/map/FloorPopulation.h"
#include "pso/map/MapSetData.h"
#include "pso/map/TSetEvtDestroy.h"
#include "pso/network/client_id.h"
#include "pso/network/protocol/subcmd_6x.h"
#include "pso/npc/NpcPartnerControl.h"
#include "pso/object/base/TObjCharaHelpers.h"
#include "pso/player/LocalClientId.h"
#include "pso/player/PlayerCommands.h"
#include "pso/player/PlayerSlots.h"
#include "pso/player/TObjPlayer.h"
#include "pso/system/MainPhaseState.h"
#include "pso/system/scene/TScene.h"
#include "pso/system/scene/TSceneMaterial.h"
#include "pso/ui/keyboard/SystemBootInit.h"
#include "pso/ui/keyboard/TKeyBoardControl.h"

#include <vector>

namespace {
// main_phase_table's offline game: init_offline_game_scene, dispatch_offline_main_frame (SystemBootInit.cpp).
constexpr s32 offline_game_phase = 14;
// The floor asked for, as episode 1 or 2 and floor 0 to 17, or 0 for none; the game's updates since boot, and the
// update of the ask and the first update on that floor after it, or -1 (actor_frame_tick starts again at each area's
// load).
int start_episode;
int start_floor;
s32 updates;
s32 asked_tick = -1;
s32 arrived_tick = -1;

// The rooms' pass. The updates the floor is left alone after its load, so the set manager's first step has put the rows
// in the world and the floor's own start (a boss's entrance) is past; and those the player stays at an object's row,
// which is past the three updates an event's collision waits (TObjEvtCollision), at a room's middle and at an enemy's
// row, at a wave made by the pass, and the updates the player is kept alive past a stay.
constexpr s32 settle_ticks = 300;
constexpr s32 object_ticks = 15;
constexpr s32 room_ticks = 60;
constexpr s32 enemy_ticks = 60;
constexpr s32 wave_ticks = 90;
constexpr s32 safe_ticks = 60;
// Enemies' rows nearer than this to a stop already made share it.
constexpr f32 enemy_apart = 50.0f;
// A set row's flags (TSetManager.cpp): 1 a quest unhid it on another floor, 2 its object lives, 8 it is gone for good.
// An event's (TSetEvtDestroy.cpp, AreaEventSet.cpp): 2 and 4 from its start, 8 and 0x10 from its wave's end.
constexpr s16 row_made = 2 | 8;
constexpr s16 row_taken = 1 | 2 | 8;
constexpr s16 event_begun = 2 | 4 | 8 | 0x10;

// A place of the pass: where the player is put, the updates it stays, and the room and wave whose rows are made
// there, wave -1 for none.
struct Stop {
    Vec position;
    s32 ticks;
    s16 room;
    s16 wave;
};
preburst_rooms_state rooms;
std::vector<Stop> stops;
size_t next_stop;
s32 stop_ends;
bool waves_listed;
// The scene's rooms and those the game found the player in, and the rows seen made at a stay's end.
std::vector<s32> room_ids;
std::vector<bool> room_seen;
std::vector<bool> object_seen;
std::vector<bool> enemy_seen;

void add_stop(const Vec& position, s32 ticks, f32 apart, size_t from) {
    for (size_t i = from; i < stops.size(); i++) {
        const f32 x = stops[i].position.x - position.x;
        const f32 y = stops[i].position.y - position.y;
        const f32 z = stops[i].position.z - position.z;
        if (x * x + y * y + z * z < apart * apart)
            return;
    }
    stops.push_back({position, ticks, 0, -1});
}

// The stops of the floor as it stands: each object's row, where an event's collision is met at its own place, then
// each room's middle, then the enemies' rows, by which time the events the objects began have made their waves.
void floor_stops() {
    const FloorObjectSetRow* objects = get_active_floor_object_rows(start_floor);
    const EnemySetRecord* enemies = get_active_floor_enemy_rows(start_floor);
    const s32 object_count = objects != NULL ? get_obj_table_entry(start_floor) : 0;
    const s32 enemy_count = enemies != NULL ? get_object_type(start_floor) : 0;
    for (s32 i = 0; i < object_count; i++) {
        if (objects[i].type != -1)
            add_stop(objects[i].placement.position, object_ticks, 1.0f, 0);
    }
    if (scene_material_root != NULL) {
        for (s32 i = 0; i < scene_material_root->count; i++) {
            const SceneMaterialSection& section = scene_material_root->sections[i];
            bool known = section.id < 0;
            for (size_t k = 0; k < room_ids.size(); k++)
                known = known || room_ids[k] == section.id;
            if (known)
                continue;
            room_ids.push_back(section.id);
            stops.push_back({section.position, room_ticks, 0, -1});
        }
    }
    const size_t first_enemy = stops.size();
    for (s32 i = 0; i < enemy_count; i++) {
        if (enemies[i].type != -1)
            add_stop(enemies[i].placement.position, enemy_ticks, enemy_apart, first_enemy);
    }
    room_seen.assign(room_ids.size(), false);
    object_seen.assign(object_count > 0 ? (size_t)object_count : 0, false);
    enemy_seen.assign(enemy_count > 0 ? (size_t)enemy_count : 0, false);
    rooms.rooms = (int32_t)room_ids.size();
}

// The stops for what the floor's own events left unmade: one for each room and wave with such a row, at its first.
void wave_stops() {
    const FloorObjectSetRow* objects = get_active_floor_object_rows(start_floor);
    const EnemySetRecord* enemies = get_active_floor_enemy_rows(start_floor);
    const auto add = [](const Vec& position, s16 room, s16 wave) {
        for (size_t i = 0; i < stops.size(); i++) {
            if (stops[i].room == room && stops[i].wave == wave)
                return;
        }
        stops.push_back({position, wave_ticks, room, wave});
    };
    stops.clear();
    next_stop = 0;
    for (size_t i = 0; i < enemy_seen.size(); i++) {
        if (enemies[i].type != -1 && (enemies[i].flags & row_taken) == 0 && enemies[i].placement.wave >= 0)
            add(enemies[i].placement.position, enemies[i].placement.room, enemies[i].placement.wave);
    }
    for (size_t i = 0; i < object_seen.size(); i++) {
        if (objects[i].type != -1 && (objects[i].flags & row_taken) == 0 && objects[i].placement.wave >= 0)
            add(objects[i].placement.position, objects[i].placement.room, objects[i].placement.wave);
    }
}

// What a stay's end shows: the room the game finds the player in (find_section_at_position, the scene's own search),
// the rows with an object, and the events begun.
void count_floor(TObjPlayer* player) {
    const FloorObjectSetRow* objects = get_active_floor_object_rows(start_floor);
    const EnemySetRecord* enemies = get_active_floor_enemy_rows(start_floor);
    const FloorEventSet* events = floor_event_sets[start_floor];
    const s32 room = find_section_at_position(&player->position);
    rooms.reached = 0;
    rooms.missed = -1;
    for (size_t i = 0; i < room_ids.size(); i++) {
        if (room_ids[i] == room)
            room_seen[i] = true;
        if (room_seen[i])
            rooms.reached++;
        else if (rooms.missed < 0 || room_ids[i] < rooms.missed)
            rooms.missed = room_ids[i];
    }
    rooms.objects = 0;
    rooms.objects_made = 0;
    for (size_t i = 0; i < object_seen.size(); i++) {
        if (objects[i].type == -1)
            continue;
        if ((objects[i].flags & row_made) != 0)
            object_seen[i] = true;
        rooms.objects++;
        rooms.objects_made += object_seen[i];
    }
    rooms.enemies = 0;
    rooms.enemies_made = 0;
    for (size_t i = 0; i < enemy_seen.size(); i++) {
        if (enemies[i].type == -1)
            continue;
        if ((enemies[i].flags & row_made) != 0)
            enemy_seen[i] = true;
        rooms.enemies++;
        rooms.enemies_made += enemy_seen[i];
    }
    rooms.events = events != NULL ? events->count : 0;
    rooms.events_begun = 0;
    for (s32 i = 0; i < rooms.events; i++)
        rooms.events_begun += (events->records[i].flags & event_begun) != 0;
}

// One update of the pass, on the floor asked for.
void rooms_step() {
    if (rooms.state != PREBURST_ROOMS_WAITING && rooms.state != PREBURST_ROOMS_RUNNING)
        return;
    TObjPlayer* player = get_player_by_client_id(local_client_id);
    if (get_current_floor() != start_floor || get_key_state() != 0 || player == NULL) {
        rooms.state = PREBURST_ROOMS_LEFT; // the game took the player off the floor
        return;
    }
    if (updates < arrived_tick + settle_ticks || updates < stop_ends || active_set_floor != start_floor)
        return;
    if (rooms.state == PREBURST_ROOMS_WAITING) {
        floor_stops();
        rooms.state = PREBURST_ROOMS_RUNNING;
    }
    count_floor(player);
    if (next_stop == stops.size() && !waves_listed) {
        waves_listed = true;
        wave_stops();
    }
    if (next_stop == stops.size()) {
        rooms.state = PREBURST_ROOMS_DONE;
        return;
    }
    const Stop& stop = stops[next_stop++];
    send_6x24_teleport_player((u16)local_client_id, &stop.position, 0);
    reset_cameras_to_actor(player, 0);
    update_player_field((u16)local_client_id, stop.ticks + safe_ticks);
    if (stop.wave >= 0) {
        rooms.unhidden_enemies += unhide_enemies_at(start_floor, stop.room, stop.wave);
        rooms.unhidden_objects += unhide_room_set_objects(start_floor, stop.room, stop.wave);
        rooms.groups++;
    }
    rooms.stops++;
    stop_ends = updates + stop.ticks;
}
} // namespace

extern "C" void preburst_floor_start(int episode, int floor) {
    start_episode = episode;
    start_floor = floor;
}

extern "C" void preburst_floor_rooms(void) { rooms.state = PREBURST_ROOMS_WAITING; }

extern "C" void preburst_floor_poll(void) {
    updates++;
    if (start_episode == 0 || main_phase_state.cur != offline_game_phase)
        return;
    if (asked_tick >= 0) {
        if (arrived_tick < 0 && get_current_floor() == start_floor && get_key_state() == 0)
            arrived_tick = updates;
        else if (arrived_tick >= 0)
            rooms_step();
        return;
    }
    // Pioneer 2 of the episode the menus chose (select_episode: 0 is Episode I, 1 Episode II), loaded, with the local
    // player made and no floor change already asked for.
    if (selected_episode != start_episode - 1 || get_current_floor() != 0 || get_key_state() != 0)
        return;
    if (start_floor == 0) { // Pioneer 2 itself: the menus' own load, nothing to ask
        asked_tick = updates;
        arrived_tick = updates;
        return;
    }
    TObjPlayer* player = get_player_by_client_id(local_client_id);
    if (player == NULL)
        return;
    floor_transition_state.set_next_floor(start_floor, get_floor_map_terrain(start_floor));
    mark_area_change_pending();
    send_inter_level_warp_all(floor_transition_state.get_next_floor());
    send_6x21_inter_level_warp(player, floor_transition_state.get_next_floor());
    asked_tick = updates;
}

extern "C" void preburst_floor_get(preburst_floor_state* state) {
    state->episode = selected_episode + 1;
    state->floor = get_current_floor();
    state->area = get_current_floor_area();
    state->asked_tick = asked_tick;
    state->arrived_tick = arrived_tick;
    state->tick = updates;
}

extern "C" void preburst_floor_rooms_get(preburst_rooms_state* state) { *state = rooms; }
