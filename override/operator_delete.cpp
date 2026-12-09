// sonar-override: psov3 .text:0x8007EB74 portability
// The game's global operator delete, which replaces the process's: a block in the console's memory goes back to the
// game's heap, as the game's own, and any other to the host's, whichever thread frees it (seam/heap.c). Null is not
// in the console's memory, so it goes to the host's free, which does nothing with it, as C++ asks of every delete.
#include <cstdlib>

#if defined(__DREAMCAST__)
#include <sonar/kit/dolphin_sdk/dolphin_sdk.h>
#endif

#include "preburst_seam.h"

void operator delete(void *p) throw() {
    if (preburst_heap_owns(p)
#if defined(__DREAMCAST__)
        || sl_dolphin_sdk_owns_alloc(p)
#endif
    ) {
        xfree(p);
    } else {
        std::free(p);
    }
}
