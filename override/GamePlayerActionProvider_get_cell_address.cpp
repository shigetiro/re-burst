// sonar-override: psov3 .text:0x802A7328 portability
// Game action motion cell addressing: matches GamePlayerActionProvider.cpp on desktop and clamps/wraps the set index
// to the allocated 1-set (256 KiB) or 2-set (512 KiB) motion buffer on Dreamcast.
#if defined(__DREAMCAST__)
#include <dolphin/os/OSAlloc.h>
#endif

u8 *GamePlayerActionProvider::get_cell_address(s32 set, s32 slot) {
#if defined(__DREAMCAST__)
    set = (game_action_motion_buffer != NULL && OSReferentSize(game_action_motion_buffer) >= 0x80000u) ? (set & 1) : 0;
#endif
    return game_action_motion_buffer + (slot + set * get_motion_count()) * PLAYER_MOTION_CELL_SIZE;
}
