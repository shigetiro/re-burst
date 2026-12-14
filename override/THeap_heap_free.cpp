// sonar-override: psov3 .text:0x8014106C portability
// THeap's free, the game's lines with the end of the list tested and the nodes' bytes scaled. The game's walk to the
// first free node at or after the block has no test for the list's end, and for the pools of alignment 16 and 32 the
// console needs none: a pool's first free node is the pool's bytes less a header's 8, and a block's node is a multiple
// of the alignment, so the last free node always keeps 8 bytes or 24 that no block takes. The pool of alignment 8, the
// message log's, has no such bytes, on the console either: a block can take its last free node whole, and the free of a
// block after it then reads a null node's next. Before the pools counted the console's bytes
// (override/THeap_heap_alloc.cpp) the host's header of 16 bytes left the pools of alignment 16 such a node too, the
// crash of the random walk on Episode II's floor 14, where Barba Ray's splashes fill alt_heap. Here the walk stops at
// the list's end and the block becomes the last free node.
//
// The pool counts the console's bytes (seam/preburst_seam.h, The heap), so a node's size is the console's and its
// bytes on the host that size times PREBURST_POOL_SCALE: a node's end, where the game joins it to the next, is its
// address and its size scaled. Every other line is the game's.
//
// In a build with AddressSanitizer (./preburst sanitize) the function also marks the freed block for it
// (seam/preburst_seam.h, The heap; override/THeap_heap_alloc.cpp marks the pool and each block): the block's bytes are
// poisoned again, to the end of the free node the block is now part of, so a read or a write of a freed block is
// reported at its line. Before the list changes it also tells the seam of a block that is free already, a free node or
// inside one, or whose header is none (a pointer into a live block): the list is about to be broken as in any build,
// and the sanitizer's report names who freed it. The function reads and writes the headers, which are poisoned, so it
// is not instrumented. The nodes, their addresses and their sizes are those of any build, and without the sanitizer
// the marks' lines are not compiled.
//
// Nothing in the decompilation retires it: the list's end is the console's own, the nodes' bytes are the host's scaled
// count of the console's, and the marks are the host's sanitizer's. A host of 4-byte pointers has the console's header
// and scale and needs the end's test and the marks alone.
//
// Each block freed is told to the draw distance's seam (seam/preburst_seam.h, The draw distance), as
// override/THeap_heap_alloc.cpp tells it of each block taken. Nothing in the decompilation retires that line: the hook
// is the port's enhancement.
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

PREBURST_POOL_HEADERS void THeap::heap_free(void *ptr) {
#if defined(__DREAMCAST__)
    if (ptr == NULL) {
        return;
    }
    preburst_distance_block(ptr, 0);
    preburst_dc_theap_hdr *hdr = ((preburst_dc_theap_hdr *)ptr) - 1;
    if (hdr->prev != NULL) {
        hdr->prev->next = hdr->next;
    } else {
        heap_nodes = (heap_node *)hdr->next;
    }
    if (hdr->next != NULL) {
        hdr->next->prev = hdr->prev;
    }
    pad_0C = pad_0C >= hdr->tracked ? (pad_0C - hdr->tracked) : 0;
    xfree((u8 *)ptr - hdr->hdr_bytes);
#else
    const u8 *data = (u8 *)ptr;
    if (ptr == NULL) {
        return;
    } else {
        preburst_distance_block(ptr, 0);
        heap_node *prev_node = heap_nodes;
        heap_node *node;

        for (; node = prev_node->next, node != NULL && node < HEAP_NODE_OF(data); prev_node = node)
            ;

#ifdef PREBURST_POOL_MARKS
        int live_block = 1;
        if ((node != NULL && (u8 *)&node->next == (u8 *)HEAP_NODE_OF(data)) ||
            ((u8 *)&prev_node->next + prev_node->remaining_size * PREBURST_POOL_SCALE) > (u8 *)HEAP_NODE_OF(data) ||
            !preburst_pool_is_poisoned(HEAP_NODE_OF(data))) {
            live_block = 0;
            preburst_pool_bad_free(this, ptr);
        }
#endif

        if (node != NULL &&
            ((u8 *)&HEAP_NODE_OF(data)->next + HEAP_NODE_OF(data)->remaining_size * PREBURST_POOL_SCALE) ==
                (u8 *)&node->next) {
            HEAP_NODE_OF(data)->next = node->next;
            HEAP_NODE_OF(data)->remaining_size += node->remaining_size;
        } else {
            HEAP_NODE_OF(data)->next = node;
        }

        if (((u8 *)&prev_node->next + prev_node->remaining_size * PREBURST_POOL_SCALE) == (u8 *)HEAP_NODE_OF(data)) {
            prev_node->next = HEAP_NODE_OF(data)->next;
            prev_node->remaining_size += HEAP_NODE_OF(data)->remaining_size;
        } else {
            prev_node->next = HEAP_NODE_OF(data);
        }

#ifdef PREBURST_POOL_MARKS
        // The free node the block is part of now: the one before it, when the two joined, else its own.
        if (live_block) {
            if (((u8 *)&prev_node->next + prev_node->remaining_size * PREBURST_POOL_SCALE) <= data) {
                prev_node = prev_node->next;
            }
            preburst_pool_poison(ptr,
                                 ((u8 *)&prev_node->next + prev_node->remaining_size * PREBURST_POOL_SCALE) - data);
        }
#endif
    }
#endif
}
