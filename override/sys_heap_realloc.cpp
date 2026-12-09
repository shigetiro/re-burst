// sonar-override: psov3 .text:0x803DE960 portability
// System heap reallocation: uses OSAllocFromHeap/OSFreeToHeap on desktop (matching original) and copies the exact
// valid overlap length on Dreamcast before releasing the old block via free_to_sys_heap.
void *sys_heap_realloc(void *ptr, u32 size) {
#if defined(__DREAMCAST__)
    void *p = sys_alloc(size);
    if (p == NULL)
        return NULL;
    if (ptr != NULL) {
        const u32 old_size = (u32)OSReferentSize(ptr);
        const u32 copy_size = old_size != 0u && old_size < size ? old_size : size;
        move_data(p, ptr, copy_size);
        free_to_sys_heap(ptr);
    }
    return p;
#else
    void *p = OSAllocFromHeap(sys_heap_handle, size);
    move_data((p), (ptr), size);
    OSFreeToHeap(sys_heap_handle, ptr);
    return p;
#endif
}
