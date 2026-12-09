// sonar-override: psov3 .text:0x80147A80 portability
// The game's global operator delete[], as its operator delete (override/operator_delete.cpp), with the game's own check
// for null.
#include <cstdlib>

#if defined(__DREAMCAST__)
#include <sonar/kit/dolphin_sdk/dolphin_sdk.h>
#endif

#include "preburst_seam.h"

void operator delete[](void *allocation) throw() {
    if (allocation != NULL) {
        if (preburst_heap_owns(allocation)
#if defined(__DREAMCAST__)
            || sl_dolphin_sdk_owns_alloc(allocation)
#endif
        ) {
            xfree(allocation);
        } else {
            std::free(allocation);
        }
    }
}
