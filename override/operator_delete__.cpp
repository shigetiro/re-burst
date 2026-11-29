// sonar-override: psov3 .text:0x80147A80 portability
// The game's global operator delete[], as its operator delete (override/operator_delete.cpp), with the game's own check
// for null.
#include <cstdlib>

#include "preburst_seam.h"

void operator delete[](void *allocation) throw() {
    if (allocation != NULL) {
        if (preburst_heap_owns(allocation)) {
            xfree(allocation);
        } else {
            std::free(allocation);
        }
    }
}
