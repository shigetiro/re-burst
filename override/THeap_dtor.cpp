// sonar-override: psov3 .text:0x801411BC portability
// THeap's destructor: identical to THeap.cpp on desktop, and frees all live allocations tracked on the unified
// console heap on Dreamcast (see override/THeap_THeap.cpp and override/THeap_heap_alloc.cpp).
#include "preburst_seam.h"

#if defined(__DREAMCAST__) && !defined(PREBURST_DC_THEAP_HDR_DEFINED)
#define PREBURST_DC_THEAP_HDR_DEFINED
struct preburst_dc_theap_hdr {
    preburst_dc_theap_hdr *prev;
    preburst_dc_theap_hdr *next;
    u32 tracked;
    u32 hdr_bytes;
};
static_assert(sizeof(preburst_dc_theap_hdr) == 16, "Dreamcast THeap block header is 16 bytes");
#endif

THeap::~THeap() {
#if defined(__DREAMCAST__)
    preburst_dc_theap_hdr *hdr = (preburst_dc_theap_hdr *)heap_nodes;
    while (hdr != NULL) {
        preburst_dc_theap_hdr *next = hdr->next;
        u8 *ptr = (u8 *)(hdr + 1);
        preburst_distance_block(ptr, 0);
        xfree(ptr - hdr->hdr_bytes);
        hdr = next;
    }
    heap_nodes = NULL;
    pad_0C = 0;
#else
    xfree(heap_nodes);
#endif
}
