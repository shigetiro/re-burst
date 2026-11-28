// sonar-override: psov3 .text:0x80147A80 portability
// The game's global operator delete[], as its operator delete (override/operator_delete.cpp), with the game's own check
// for null. It is declared as the game's memory.h declares it, without the noexcept of <new>'s, so GCC warns of the
// difference here as at the header's, until pso-decomp's header gives it.
#include <cstdlib>

#include "osp_seam.h"

void operator delete[](void *allocation) {
    if (allocation != NULL) {
        if (osp_heap_owns(allocation)) {
            xfree(allocation);
        } else {
            std::free(allocation);
        }
    }
}
