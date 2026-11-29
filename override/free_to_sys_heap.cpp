// sonar-override: psov3 .text:0x803DE8E4 seam
// Every block of the game's heap goes back through here (sys_allocator_func_table, memory.cpp): the game's line, and
// the block's size handed to the models' seam first, so everything bound inside it is unbound (seam/models.cpp).
#include "preburst_seam.h"

void free_to_sys_heap(void *ptr) {
    if (ptr != NULL)
        preburst_models_free(ptr, (u32)OSReferentSize(ptr));
    OSFreeToHeap(sys_heap_handle, ptr);
}
