// SPDX-License-Identifier: GPL-3.0-or-later
// The game's main and the phases it enters. The game's main compiles as preburst_game_main (CMakeLists.txt), with C++'s
// linkage, as the game's headers declare it (object/base/TObjCharaHelpers.h), so the C adapter reaches it through
// preburst_game_run here. main's override records each phase it enters, which the adapter prints when the run ends.
// The game's start of another program of its disc boots the disc again, through the Dolphin SDK kit.
#include "preburst_seam.h"

#include <sonar/kit/dolphin_sdk/dolphin_sdk.h>

#include <atomic>

// The game's main, under the name the build gives it.
void preburst_game_main(void);

namespace {
int32_t phases[PREBURST_PHASES_KEPT];
// The phases entered: written by the game's thread, read by any. A phase is stored before the count that shows it.
std::atomic<uint32_t> phase_count{0};
// The last phase entered, or -1.
std::atomic<int32_t> phase_now{-1};
} // namespace

extern "C" void preburst_phase_enter(int32_t phase) {
    const uint32_t n = phase_count.load(std::memory_order_relaxed);
    if (n < PREBURST_PHASES_KEPT)
        phases[n] = phase;
    phase_count.store(n + 1, std::memory_order_release);
    phase_now.store(phase, std::memory_order_relaxed);
}

extern "C" int32_t preburst_phase_current(void) { return phase_now.load(std::memory_order_relaxed); }

extern "C" uint32_t preburst_phases(int32_t* out, uint32_t capacity) {
    const uint32_t n = phase_count.load(std::memory_order_acquire);
    const uint32_t kept = n < PREBURST_PHASES_KEPT ? n : PREBURST_PHASES_KEPT;
    for (uint32_t i = 0; i < kept && i < capacity; i++)
        out[i] = phases[i];
    return n;
}

extern "C" void preburst_game_run(void) { preburst_game_main(); }

extern "C" void preburst_start_program(const char* path) { sl_dolphin_sdk_start_program(path); }
