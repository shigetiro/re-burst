// SPDX-License-Identifier: GPL-3.0-or-later
// The seams' functions that the overrides and the adapter call, with C linkage. An override of kind `seam` reaches
// sonarlib through them, and one of kind `portability` reaches anything beyond the console's arithmetic through them
// (CONTRIBUTING.md). The game's units find this header on their include path (CMakeLists.txt). It takes only
// <stdint.h>, so every game unit, C or C++, can include it.
#ifndef OSP_SEAM_H
#define OSP_SEAM_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// --- The frame (seam/frame.c) -------------------------------------------------------------------------------------

// Begins the game's frame and adds its view: the render mode's whole frame, cleared to the copy clear color the game
// last set (GXSetCopyClear) and to the far depth. A frame already open stays open, as the game's load screens begin
// again before they present. Nothing happens when the render module refuses a frame. The game's thread.
void osp_frame_begin(void);
// Submits the open frame. With no frame open it does nothing. The game's thread.
void osp_frame_end(void);
// The game's present interval, in retraces: the runtime ticks once each `interval` retraces, so that each tick is one
// of the game's frames. An interval below 1 is taken as 1. Any thread.
void osp_frame_set_interval(int32_t interval);

// --- GX's state (seam/gx_stubs.c) ---------------------------------------------------------------------------------

// The copy clear color and depth the game last set with GXSetCopyClear: RGBA, and the depth as the EFB's 24 bits.
// GXInit's dark gray and 0xFFFFFF, the far depth, before the game sets them. Either pointer may be NULL. The game's
// thread.
void osp_gx_copy_clear(uint8_t rgba[4], uint32_t* depth);

// --- The heap (seam/heap.c) ---------------------------------------------------------------------------------------

// Whether a new block comes from the host's heap rather than the game's: inside sonarlib's host scope, on a thread
// that is not one of the game's, or while `game_heap` is NULL, before the game's heap exists. Any thread.
int osp_heap_is_host(const void* game_heap);
// Whether `block` lies in the console's main memory, where the game's heap is, so it goes back to the game's heap.
// 0 for NULL and with no main memory. Any thread.
int osp_heap_owns(const void* block);

// --- MusyX's sound groups (seam/musyx.c) --------------------------------------------------------------------------

// The game's sndPushGroup of a group in the console's form, with the sizes of its project, sample directory and pool:
// the group converted to the host's order through kits/musyx and pushed. Returns what sndPushGroup returned, or 0,
// logged, when the group does not convert, which then reaches MusyX neither in its push nor in its pop. The game's
// thread.
uint32_t osp_musyx_push(void* project, uint32_t project_size, uint16_t gid, void* samples, void* sdir,
                        uint32_t sdir_size, void* pool, uint32_t pool_size);
// The game's sndPopGroup: pops the last group pushed and frees its copies. Returns what sndPopGroup returned. The
// game's thread.
uint32_t osp_musyx_pop(void);

// --- The boot (seam/boot.cpp) -------------------------------------------------------------------------------------

// The most phases osp_phase_enter keeps; later ones are counted but not kept.
#define OSP_PHASES_KEPT 64
// Records that the game's main loop enters `phase`, an index of main_phase_table. The game's thread.
void osp_phase_enter(int32_t phase);
// The phases entered so far, in order: copies up to `capacity` of them to `phases` and returns how many were entered,
// which may be more than it copied. Any thread.
uint32_t osp_phases(int32_t* phases, uint32_t capacity);
// Runs the game's main, which ends by resetting the console (shutdown_and_reset_system) and returns only when the
// reset fails. The game's thread.
void osp_game_run(void);

#ifdef __cplusplus
}
#endif

#endif
