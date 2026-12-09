// sonar-override: psov3 .text:0x803DE8E4 seam
// Every block of the game's heap goes back through here (sys_allocator_func_table, memory.cpp): the game's line, and
// the block's size handed to the models' seam first, so everything bound inside it is unbound (seam/models.cpp).
#if defined(__DREAMCAST__)
#include <sonar/kit/dolphin_sdk/dolphin_sdk.h>
#include <stdlib.h>
#endif

#include "preburst_seam.h"

void free_to_sys_heap(void *ptr) {
    if (ptr == NULL)
        return;
#if defined(__DREAMCAST__)
    if (!preburst_heap_owns(ptr) && !sl_dolphin_sdk_owns_alloc(ptr)) {
        free(ptr);
        return;
    }
#endif
    preburst_models_free(ptr, (u32)OSReferentSize(ptr));
    OSFreeToHeap(sys_heap_handle, ptr);
}
