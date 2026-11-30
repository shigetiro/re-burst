// SPDX-License-Identifier: GPL-3.0-or-later
// The floor a test starts on (adapter/preburst_port.c, --start-floor), and the floor the game stands on, for the run's
// line. A headless run cannot walk a new character to the Caves, so the port asks the game for the floor the way the
// game's own warps ask: every floor change of the offline game is FloorTransition::set_next_floor with the floor and
// the map variant the game drew for it, then mark_area_change_pending, which the offline game's next frame answers with
// run_offline_area_transfer (OfflineGameScene.cpp), the teleporter's load. The quest VM's go_floor opcode
// (qst_op_go_floor, QuestOpcodeHandlers.cpp), which takes a quest's player to any floor of the episode, is those two
// and the two warp messages for the party, send_inter_level_warp_all and send_6x21_inter_level_warp;
// preburst_floor_poll runs the same four, once. With no floor asked for it does nothing, so the game is the game.
#include "preburst_seam.h"

#include "pso/map/FloorArea.h"
#include "pso/map/FloorMapSelection.h"
#include "pso/network/client_id.h"
#include "pso/network/protocol/subcmd_6x.h"
#include "pso/npc/NpcPartnerControl.h"
#include "pso/object/base/TObjCharaHelpers.h"
#include "pso/player/LocalClientId.h"
#include "pso/player/PlayerSlots.h"
#include "pso/system/MainPhaseState.h"
#include "pso/ui/keyboard/SystemBootInit.h"
#include "pso/ui/keyboard/TKeyBoardControl.h"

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
} // namespace

extern "C" void preburst_floor_start(int episode, int floor) {
    start_episode = episode;
    start_floor = floor;
}

extern "C" void preburst_floor_poll(void) {
    updates++;
    if (start_episode == 0 || main_phase_state.cur != offline_game_phase)
        return;
    if (asked_tick >= 0) {
        if (arrived_tick < 0 && get_current_floor() == start_floor && get_key_state() == 0)
            arrived_tick = updates;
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
