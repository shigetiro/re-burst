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
    const int is_ci = (header->format == 8 || header->format == 9 || header->format == 10);
    // 640x480 screen-capture and 256x256 IA4 shadow-map render targets (CameraCapture / GinjaRenderTarget) are
    // GPU-only GXCopyTex keys on sonarlib and are never CPU-written; allocating a 32-byte token saves 664-1264 KiB of
    // Main RAM across menus, town, and stages.
    const int is_render_target =
        (header->width == 640u && header->height == 480u &&
         (header->format == 4u || header->format == 5u || header->format == 6u)) ||
        (header->width == 256u && header->height == 256u && header->format == 2u);
    const u32 alloc_bytes = ((preburst_texture_is_direct_upload() && !is_ci) || is_render_target) ? 32u : header->size;
    u32 *pixels = (u32 *)OSAllocFromHeap(sys_heap_handle, alloc_bytes);
#else
    u32 *pixels = (u32 *)OSAllocFromHeap(locked_cache_heap_handle, header->size);
#endif
    if (pixels == NULL) {
        ret = 3;
    } else {
        header->pixels = pixels;
    }
    return ret;
}
