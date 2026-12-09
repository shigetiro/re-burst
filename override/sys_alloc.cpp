// sonar-override: psov3 .text:0x803DE8BC portability
// System heap allocation: uses OSAllocFromHeap on all targets (unified host C heap on stock 16 MB Dreamcast via
// dolphin_sdk's console unified heap, static arena on desktop and 32 MB Dreamcast).
void *sys_alloc(u32 size) {
    return OSAllocFromHeap(sys_heap_handle, size);
}
