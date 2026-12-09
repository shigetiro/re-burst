// sonar-override: psov3 .text:0x803DB1B4 portability
// Texture pixel buffer allocation: uses locked_cache_heap_handle on desktop (matching original) and unifies onto
// sys_heap_handle on Dreamcast so the constrained main arena is never fragmented across two fixed partitions.
#include "preburst_seam.h"

#if defined(__DREAMCAST__)
extern OSHeapHandle sys_heap_handle;
#endif

s32 alloc_buffer_from_heap(GinjaTextureHeader *header) {
    s32 ret = 0;
#if defined(__DREAMCAST__)
    void *pixels = OSAllocFromHeap(sys_heap_handle, header->size);
#else
    void *pixels = OSAllocFromHeap(locked_cache_heap_handle, header->size);
#endif
    if (pixels == 0) {
        ret = 3;
    } else {
        header->pixels = (u32 *)pixels;
    }
    return ret;
}
