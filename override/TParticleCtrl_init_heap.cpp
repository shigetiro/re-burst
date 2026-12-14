// sonar-override: psov3 .text:0x800867E4 portability
// Particle heap init: identical to TParticle.cpp on desktop, and capped to 256 KiB on Dreamcast so frontend/menu
// scenes do not reserve a full 1 MiB particle pool out of the constrained Dreamcast sys_heap_handle.
#include "pso/effect/particle/TParticleBehaiv.h"

void TParticleCtrl::init_heap(u32 size) {
    if (heap == NULL) {
#if defined(__DREAMCAST__)
        if (size > 0x20000u)
            size = 0x20000u;
#endif
        heap = new THeap(size, 0x10);
    }
}
