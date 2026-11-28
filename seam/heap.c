// SPDX-License-Identifier: GPL-3.0-or-later
// Which heap a block of the game's global operator new and delete belongs to (sonarlib's docs/steps/pso-14.md, The
// heap). The game's operators replace the global ones for the whole process, so sonarlib's C++ code, RmlUi's and the
// GPU driver's reach them too, from threads that are not the game's and before the game has a heap. Those take the
// host's heap; the game's threads take the game's once it exists. A block is freed by where it lies, so it goes back to
// the heap it came from whichever thread frees it. Animal Crossing's port has the same rule (JKRHeap.cpp), without
// the heap's condition.
#include "osp_seam.h"

#include <sonar/alloc.h>
#include <sonar/kit/dolphin_os/dolphin_os.h>
#include <sonar/os.h>

#include <stddef.h>

int osp_heap_is_host(const void* game_heap) {
    return game_heap == NULL || sl_mem_is_in_host_scope() || sl_os_thread_current().id == 0;
}

int osp_heap_owns(const void* block) {
    const unsigned char* base = (const unsigned char*)sl_dolphin_os_memory_base();
    if (base == NULL || block == NULL)
        return 0;
    const unsigned char* at = (const unsigned char*)block;
    return at >= base && (size_t)(at - base) < sl_dolphin_os_memory_size();
}
