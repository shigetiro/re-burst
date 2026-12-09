// sonar-override: psov3 .text:0x803DE90C portability
// Zeroed system heap allocation: uses OSAllocFromHeap (unified host C heap on stock 16 MB Dreamcast) and guards
// against NULL before zeroing on Dreamcast.
void *sys_calloc(s32 count, s32 size) {
    const u32 total = (u32)count * (u32)size;
    void *p = OSAllocFromHeap(sys_heap_handle, total);
#if defined(__DREAMCAST__)
    if (p == NULL)
        return NULL;
#endif
    fill_memory(p, 0, total);
    return p;
}
