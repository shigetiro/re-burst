// sonar-override: psov3 .text:0x8007EB94 portability
// The game's global operator new, which replaces the process's: on the host's heap for every caller that is not the
// game's or before the game's heap exists, else on the game's, as the game's own (seam/heap.c). A host block has at
// least a byte, as C++ asks of every new, and a failed one throws, as C++'s does.
#include <cstdlib>
#include <new>

#include "pso/system/AllocatorCallbacks.h"
#include "preburst_seam.h"

void *operator new(size_t size) {
    if (preburst_heap_is_host(global_allocator)) {
        void *block = std::malloc(size != 0 ? size : 1);
        if (block == NULL) {
            throw std::bad_alloc();
        }
        return block;
    }
    return xmalloc(size);
}
