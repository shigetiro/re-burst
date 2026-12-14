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
//
// The fights' pass (--fights) takes the player to the floor's enemies for a run whose presses (an input script) fight
// them: it puts the player at each room and wave of the enemy rows in turn, the same way, and stays until each row of
// it is gone for good (TSetManager's flag 8) or a limit; a wave no event made in a while is made as unhide_ene makes
// it, and the player is kept on its feet as the restore_hp opcode keeps it (apply_player_slot_status). Asked with a
// level, the pass first sets the player to that level as a battle's rules set it (apply_battle_level_reset). Asked for
// the way off (--fights-exit), the pass then goes on as a party leaves a boss's arena: it waits for the floor's area
// warp (TObjAreaWarp, any of its kinds) to live, puts the player at it the same way, and leaves the confirming to the
// presses, the warp's own window and the game's own floor change (handle_area_selection, confirm_area_transfer).
#include "preburst_seam.h"

#include "pso/camera/TCameraCtrl.h"
#include "pso/enemy/TObjEnemy.h"
#include "pso/map/FloorArea.h"
#include "pso/map/FloorMapSelection.h"
#include "pso/map/FloorPopulation.h"
#include "pso/map/FloorTransition.h"
#include "pso/map/MapSetData.h"
#include "pso/map/TSetEvtDestroy.h"
#include "pso/network/client_id.h"
#include "pso/network/protocol/subcmd_6x.h"
#include "pso/npc/NpcPartnerControl.h"
#include "pso/object/base/CollisionActorLookup.h"
#include "pso/object/base/HitEligibility.h"
#include "pso/object/base/TObjAction.h"
#include "pso/object/warp/TObjAreaWarp.h"
#include "pso/player/LocalClientId.h"
#include "pso/player/PlayerCommands.h"
#include "pso/player/PlayerSlots.h"
#include "pso/player/TObjPlayer.h"
#include "pso/player/TargetCursorList.h"
#include "pso/system/MainPhaseState.h"
#include "pso/system/scene/TScene.h"
#include "pso/system/scene/TSceneMaterial.h"
#include "pso/technique/TTecReverser.h"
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
    if (get_current_floor() != start_floor || is_area_change_pending() != 0 || player == NULL) {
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

// The fights' pass. The updates the pass stays at a group at most unless asked, waits before it makes a wave no event
// made, and waits after a group's last row is gone, so its drops land and the event that follows its wave runs. The
// player is restored under a quarter of its most HP, or under one and a half times the most it lost in one update so
// far, so that no blow seen yet can kill it (a level-1 character on a deep floor); a player killed all the same (blows
// of several enemies in one update) is revived revive_after updates later, as a mag's Reverser at death revives its
// owner (TItemMag::cast_support_technique), the group's stay held meanwhile. A player that moved less than reach_moved
// in reach_ticks while the group's nearest live enemy is farther than reach_far (a wall between them, or out of the
// script's sight) is put at that enemy, as p_setpos puts it. While the game holds the player still (its actor's hold
// flag, TObjPlayer::is_status_locked: a boss's entrance or cut, a camera's pan, a photon blast) the pass puts it
// nowhere, and the stay and the reach's wait start again once the game lets it go.
constexpr s32 fight_limit_default = 5400;
constexpr s32 fight_settle = 60;
constexpr s32 fight_after = 90;
constexpr s32 reach_ticks = 300;
constexpr f32 reach_moved = 10.0f;
constexpr f32 reach_far = 40.0f;
constexpr s32 revive_after = 240;
constexpr s32 revive_level = 0x1D; // handle_6x33_revive_player's, a Moon Atomizer's
constexpr s16 row_gone = 8;
constexpr s16 row_lives = 2;

// A room and wave of the floor's enemy rows, at its first row.
struct Group {
    s16 room;
    s16 wave;
    Vec position;
};
preburst_fights_state fights;
int32_t fight_level;                   // the level asked for (1 and up), else 0
s32 fight_limit = fight_limit_default; // the updates a group may take
std::vector<Group> groups;
size_t next_group;
s32 group_began;
s32 group_cleared;
bool group_unhidden;
s32 reach_checked;
Vec reach_from;
s32 fight_hp;
s32 fight_worst;
s32 dead_since = -1;

void fight_groups() {
    const EnemySetRecord* enemies = get_active_floor_enemy_rows(start_floor);
    const s32 count = enemies != NULL ? get_object_type(start_floor) : 0;
    for (s32 i = 0; i < count; i++) {
        if (enemies[i].type == -1 || enemies[i].placement.wave < 0)
            continue;
        bool known = false;
        for (size_t k = 0; k < groups.size() && !known; k++)
            known = groups[k].room == enemies[i].placement.room && groups[k].wave == enemies[i].placement.wave;
        if (!known)
            groups.push_back({enemies[i].placement.room, enemies[i].placement.wave, enemies[i].placement.position});
        fights.enemies++;
    }
    fights.groups = (int32_t)groups.size();
}

// The rows of the group not gone for good, and of those the ones whose object lives.
void group_rows(const Group& group, s32* left, s32* living) {
    const EnemySetRecord* enemies = get_active_floor_enemy_rows(start_floor);
    const s32 count = enemies != NULL ? get_object_type(start_floor) : 0;
    *left = 0;
    *living = 0;
    for (s32 i = 0; i < count; i++) {
        if (enemies[i].type == -1 || enemies[i].placement.room != group.room || enemies[i].placement.wave != group.wave)
            continue;
        if ((enemies[i].flags & row_gone) != 0)
            continue;
        (*left)++;
        *living += (enemies[i].flags & row_lives) != 0;
    }
}

// An enemy the game's own searches take for one (find_nearest_hittable_enemy, TObjChara.cpp): it takes hits, has an
// enemy's id, and is neither leaving (0x800) nor kept out of them (0x02000000, which a boss's controller sets for good,
// Dark Falz's and Olga Flow's, and an enemy while it is hidden, Pan Arms' halves).
bool is_target(TObjColli* actor) {
    const u16 id = actor->get_entity_id();
    return obj_is_hit_receivable(actor) && id >= 0x1000 && id < 0x4000 && (actor->actorFlags & 0x02000800) == 0;
}

// The group's live enemy nearest the player (on the ground's plane), and its distance squared, or NULL: of the targets
// among the world's enemies, those of the group's live rows and those of no row, which the game makes itself (a boss's
// forms, an enemy's young). A boss's controller stands away from its fight, Dark Falz's at its casket and Olga Flow's
// in the first form's arena.
TObjColli* nearest_enemy(const Group& group, const Vec& from, f32* distance) {
    const EnemySetRecord* enemies = get_active_floor_enemy_rows(start_floor);
    const s32 count = enemies != NULL ? get_object_type(start_floor) : 0;
    TObjColli* nearest = NULL;
    for (s32 e = registered_player_count; e < registered_player_count + registered_enemy_count; e++) {
        TObjColli* actor = entity_table[e];
        if (actor == NULL || !is_target(actor))
            continue;
        bool ours = true; // of no row, or of a live row of the group (a row not living keeps its gone object's address)
        for (s32 i = 0; i < count; i++) {
            if (enemies[i].type == -1 || (enemies[i].flags & row_lives) == 0 || enemies[i].enemy != actor)
                continue;
            ours = enemies[i].placement.room == group.room && enemies[i].placement.wave == group.wave &&
                   (enemies[i].flags & row_gone) == 0;
            break;
        }
        if (!ours)
            continue;
        const f32 x = actor->position.x - from.x;
        const f32 z = actor->position.z - from.z;
        const f32 d = x * x + z * z;
        if (nearest == NULL || d < *distance) {
            nearest = actor;
            *distance = d;
        }
    }
    return nearest;
}

// Puts the player where the group's nearest live enemy stands when it has not come nearer to it for a while.
void reach_enemy(const Group& group, TObjPlayer* player) {
    if (updates < reach_checked + reach_ticks)
        return;
    const f32 x = player->position.x - reach_from.x;
    const f32 z = player->position.z - reach_from.z;
    const bool stayed = x * x + z * z < reach_moved * reach_moved;
    reach_checked = updates;
    reach_from = player->position;
    f32 distance = 0.0f;
    TObjColli* enemy = nearest_enemy(group, player->position, &distance);
    if (!stayed || enemy == NULL || distance <= reach_far * reach_far)
        return;
    const Vec at = enemy->position;
    send_6x24_teleport_player((u16)local_client_id, &at, 0);
    reset_cameras_to_actor(player, 0);
    fights.reached++;
}

void count_fights() {
    const EnemySetRecord* enemies = get_active_floor_enemy_rows(start_floor);
    const s32 count = enemies != NULL ? get_object_type(start_floor) : 0;
    fights.defeated = 0;
    fights.made = 0;
    for (s32 i = 0; i < count; i++) {
        if (enemies[i].type == -1 || enemies[i].placement.wave < 0)
            continue;
        fights.defeated += (enemies[i].flags & row_gone) != 0;
        fights.made += (enemies[i].flags & row_made) != 0;
    }
}

// The way off the floor after its last group (--fights-exit). The updates the pass waits for an area warp to live, and
// then for the floor to change, and the updates between its checks that the player is still in the warp's range (its
// collision may move it); the player stays settle_ticks on the floor it lands on. An ending's warp (TObjAreaWarpEnding:
// Dark Falz's and Olga Flow's) changes no floor but the main phase (dispatch_select_phase), which ends the pass at
// once.
constexpr s32 exit_limit = 3600;
constexpr s32 exit_check = 300;
bool fight_exit;
s32 exit_began = -1; // the update the pass left the last group, or -1
s32 warp_lived = -1; // the first update an area warp of the floor lived, or -1
s32 exit_at = -1;    // the update the pass put the player at the warp, or -1
s32 landed_at = -1;  // the first update on the floor the player landed on, or in the phase the game went to, or -1
Vec exit_position;
f32 exit_range;

// The floor's first live area warp (in its rows' order) that leads off the floor, with its row's type, and the number
// of them.
TObjAreaWarp* live_area_warp(s32* type, s32* count) {
    const FloorObjectSetRow* objects = get_active_floor_object_rows(start_floor);
    const s32 n = objects != NULL ? get_obj_table_entry(start_floor) : 0;
    TObjAreaWarp* found = NULL;
    *count = 0;
    for (s32 i = 0; i < n; i++) {
        if (objects[i].type == -1 || (objects[i].flags & row_lives) == 0 || objects[i].object == NULL)
            continue;
        TObjAreaWarp* warp = dynamic_cast<TObjAreaWarp*>(objects[i].object);
        if (warp == NULL || warp->dest_floor == start_floor)
            continue;
        (*count)++;
        if (found == NULL) {
            found = warp;
            *type = objects[i].type;
        }
    }
    return found;
}

// Once the last group is left: waits for a live area warp and puts the player at it.
void exit_step(TObjPlayer* player) {
    if (exit_began < 0)
        exit_began = updates;
    s32 type = -1;
    s32 count = 0;
    TObjAreaWarp* warp = live_area_warp(&type, &count);
    if (warp == NULL) {
        if (updates - exit_began >= exit_limit)
            fights.state = PREBURST_ROOMS_DONE; // no way off: warp stays -1
        return;
    }
    fights.warps = count;
    fights.warp = type;
    fights.warp_to = warp->dest_floor;
    fights.warp_after = warp_lived - exit_began;
    exit_position = warp->position;
    exit_range = warp->warp_range;
    send_6x24_teleport_player((u16)local_client_id, &exit_position, 0);
    reset_cameras_to_actor(player, 0);
    exit_at = updates;
}

// Once the player is at the warp: the floor's change is the way off, and the floor it lands on its end.
void leave_step(TObjPlayer* player) {
    if (is_area_change_pending() != 0 || player == NULL)
        return; // the floor's change is on its way
    if (get_current_floor() != start_floor) {
        if (landed_at < 0) {
            landed_at = updates;
            fights.landed = get_current_floor();
        }
        if (updates - landed_at >= settle_ticks)
            fights.state = PREBURST_ROOMS_DONE;
        return;
    }
    const s32 waited = updates - exit_at;
    if (waited >= exit_limit) {
        fights.state = PREBURST_ROOMS_DONE; // the warp never took the player: landed stays -1
        return;
    }
    const f32 x = player->position.x - exit_position.x;
    const f32 z = player->position.z - exit_position.z;
    if (waited % exit_check == 0 && !player->is_status_locked() && x * x + z * z >= exit_range * exit_range) {
        send_6x24_teleport_player((u16)local_client_id, &exit_position, 0);
        reset_cameras_to_actor(player, 0);
    }
}

// One update of the pass, on the floor asked for.
void fights_step() {
    if (fights.state != PREBURST_ROOMS_WAITING && fights.state != PREBURST_ROOMS_RUNNING)
        return;
    TObjPlayer* player = get_player_by_client_id(local_client_id);
    if (exit_at >= 0) {
        leave_step(player);
        return;
    }
    if (get_current_floor() != start_floor || is_area_change_pending() != 0 || player == NULL) {
        fights.state = PREBURST_ROOMS_LEFT;
        return;
    }
    if (updates < arrived_tick + settle_ticks || active_set_floor != start_floor)
        return;
    if (fights.state == PREBURST_ROOMS_WAITING) {
        fight_groups();
        fights.state = PREBURST_ROOMS_RUNNING;
        group_began = -1;
        // As apply_battle_rules_to_players sets a battle's players to its char_level rule (the game's level index,
        // one under the level shown): the class's base stats and growths to that level, its EXP, HP and TP full.
        if (fight_level > 0)
            player->apply_battle_level_reset(fight_level - 1);
    }
    s32 warp_type;
    s32 warp_count;
    if (fight_exit && warp_lived < 0 && live_area_warp(&warp_type, &warp_count) != NULL)
        warp_lived = updates;
    const s32 hp = player->hp;
    if (fight_hp - hp > fight_worst)
        fight_worst = fight_hp - hp;
    fight_hp = hp;
    if (player->is_actor_dead()) {
        if (dead_since < 0)
            dead_since = updates;
        if (updates - dead_since == revive_after) {
            TargetCursorList targets;
            targets.count = 1;
            targets.records[0].id = (u16)player->get_entity_id();
            targets.records[0].flag = 0;
            TTecReverser::create(player, &player->position, &targets, revive_level);
            fights.revived++;
        }
        if (group_began >= 0)
            group_began++; // the stay does not run out while the player is down
        return;
    }
    dead_since = -1;
    if (hp < player->hpmax && (hp < player->hpmax / 4 || hp < fight_worst + fight_worst / 2)) {
        apply_player_slot_status((s32)local_client_id, 0xA);
        fights.restored++;
        fight_hp = player->hp;
    }
    count_fights();
    if (player->is_status_locked()) {
        if (group_began >= 0)
            group_began++; // the stay does not run out while the game holds the player
        reach_checked = updates;
        reach_from = player->position;
        return;
    }
    if (group_began >= 0) {
        const Group& group = groups[next_group];
        s32 left;
        s32 living;
        group_rows(group, &left, &living);
        const s32 stayed = updates - group_began;
        if (living == 0 && left > 0 && !group_unhidden && stayed >= fight_settle) {
            group_unhidden = true;
            fights.unhidden += unhide_enemies_at(start_floor, group.room, group.wave);
        }
        const bool unmade = living == 0 && group_unhidden && stayed >= 2 * fight_settle;
        if (left == 0 || unmade) {
            if (group_cleared < 0)
                group_cleared = updates;
            if (updates < group_cleared + fight_after)
                return;
            fights.cleared += left == 0;
        } else if (stayed < fight_limit) {
            group_cleared = -1;
            reach_enemy(group, player);
            return;
        } else {
            fights.timed_out++;
        }
        next_group++;
        group_began = -1;
    }
    // The next group with a row not gone: an earlier group's fight may have taken a later one's.
    while (next_group < groups.size()) {
        s32 left;
        s32 living;
        group_rows(groups[next_group], &left, &living);
        if (left > 0)
            break;
        fights.cleared++;
        next_group++;
    }
    if (next_group == groups.size()) {
        if (fight_exit)
            exit_step(player);
        else
            fights.state = PREBURST_ROOMS_DONE;
        return;
    }
    const Group& group = groups[next_group];
    send_6x24_teleport_player((u16)local_client_id, &group.position, 0);
    reset_cameras_to_actor(player, 0);
    update_player_field((u16)local_client_id, safe_ticks);
    fights.stops++;
    fights.group = (int32_t)next_group;
    group_began = updates;
    group_cleared = -1;
    group_unhidden = false;
    reach_checked = updates;
    reach_from = group.position;
}
} // namespace

extern "C" void preburst_floor_start(int episode, int floor) {
    start_episode = episode;
    start_floor = floor;
}

extern "C" void preburst_floor_rooms(void) { rooms.state = PREBURST_ROOMS_WAITING; }

extern "C" void preburst_floor_fights(int32_t level, int32_t limit) {
    fights.state = PREBURST_ROOMS_WAITING;
    fight_level = level;
    fight_limit = limit > 0 ? limit : fight_limit_default;
}

extern "C" void preburst_floor_fights_exit(void) {
    fight_exit = true;
    fights.warp = -1;
    fights.warp_to = -1;
    fights.landed = -1;
    fights.phase = -1;
}

extern "C" void preburst_floor_poll(void) {
    updates++;
    if (start_episode == 0)
        return;
    if (main_phase_state.cur != offline_game_phase) {
        if (exit_at >= 0 && landed_at < 0 && fights.state == PREBURST_ROOMS_RUNNING) {
            landed_at = updates; // the warp the pass took was an ending's
            fights.phase = main_phase_state.cur;
            fights.state = PREBURST_ROOMS_DONE;
        }
        return;
    }
    if (asked_tick >= 0) {
        if (arrived_tick < 0 && get_current_floor() == start_floor && is_area_change_pending() == 0)
            arrived_tick = updates;
        else if (arrived_tick >= 0) {
            rooms_step();
            fights_step();
        }
        return;
    }
    // Pioneer 2 of the episode the menus chose (select_episode: 0 is Episode I, 1 Episode II), loaded, with the local
    // player made and no floor change already asked for.
    if (selected_episode != start_episode - 1 || get_current_floor() != 0 || is_area_change_pending() != 0)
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
    request_area_change();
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

extern "C" void preburst_floor_fights_get(preburst_fights_state* state) { *state = fights; }
