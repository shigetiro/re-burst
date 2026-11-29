// sonar-override: psov3 .text:0x80147AA8 portability
// The game's global operator new[], as its operator new (override/operator_new.cpp).
#include <cstdlib>
#include <new>

#include "pso/system/AllocatorCallbacks.h"
#include "preburst_seam.h"

void *operator new[](size_t size) {
    if (preburst_heap_is_host(global_allocator)) {
        void *block = std::malloc(size != 0 ? size : 1);
        if (block == NULL) {
            throw std::bad_alloc();
        }
        return block;
    }
    return xmalloc(size);
}
