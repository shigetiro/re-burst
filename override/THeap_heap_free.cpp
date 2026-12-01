// sonar-override: psov3 .text:0x8014106C portability
// THeap's free, the game's lines with the end of the list the host has and the console does not. The game's walk to
// the first free node at or after the block has no test for the list's end, and on the console it needs none: a pool's
// first free node is the pool's bytes less a header's 8, and a block's node is a multiple of the alignment, 16 or 32,
// so the last free node always keeps 8 bytes or 24 that no block takes. The host's header is 16 bytes, a pointer and a
// size_t, which leaves a pool of alignment 16 (obj_heap, alt_heap, the particles') a last free node of whole blocks:
// a block that fits it exactly takes it whole, the list then ends below every block that lies after its last free
// node, and the free of such a block walked off its end and read a null node's next. It is the crash of the random
// walk on Episode II's floor 14, where Barba Ray's splashes fill alt_heap. Here the walk stops at the list's end and
// the block becomes the last free node; every other line is the game's. The pool of alignment 8, the message log's,
// has no such bytes on the console either.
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
// Nothing in the decompilation retires it: its walk is right for the console's header, which a matching decompilation
// keeps, and the marks are the host's sanitizer's. A host of 4-byte pointers has the console's header and needs the
// marks alone.
//
// Each block freed is told to the draw distance's seam (seam/preburst_seam.h, The draw distance), as
// override/THeap_heap_alloc.cpp tells it of each block taken. Nothing in the decompilation retires that line: the hook
// is the port's enhancement.
#include "preburst_seam.h"

PREBURST_POOL_HEADERS void THeap::heap_free(void *ptr) {
    #define heap_ptr &ptr_u8[-sizeof(heap_node)]
    #define ptr_heap ((heap_node *)heap_ptr)
    const u8 *ptr_u8 = (u8 *)ptr;
    if (ptr == NULL) {
        return;
    } else {
        preburst_distance_block(ptr, 0);
        heap_node *prev_node = heap_nodes;
        heap_node *node;

        for (; node = prev_node->next, node != NULL && node < ptr_heap; prev_node = node);

#ifdef PREBURST_POOL_MARKS
        int live_block = 1;
        if ((node != NULL && (u8 *)&node->next == heap_ptr) ||
            ((u8 *)&prev_node->next + prev_node->remaining_size) > heap_ptr ||
            !preburst_pool_is_poisoned(heap_ptr)) {
            live_block = 0;
            preburst_pool_bad_free(this, ptr);
        }
#endif

        if (node != NULL && ((u8 *)&ptr_heap->next + ptr_heap->remaining_size) == (u8 *)&node->next) {
            ptr_heap->next = node->next;
            ptr_heap->remaining_size += node->remaining_size;
        } else {
            ptr_heap->next = node;
        }

        if (((u8 *)&prev_node->next + prev_node->remaining_size) == heap_ptr) {
            prev_node->next = ptr_heap->next;
            prev_node->remaining_size += ptr_heap->remaining_size;
        } else {
            prev_node->next = ptr_heap;
        }

#ifdef PREBURST_POOL_MARKS
        // The free node the block is part of now: the one before it, when the two joined, else its own.
        if (live_block) {
            if (((u8 *)&prev_node->next + prev_node->remaining_size) <= ptr_u8) {
                prev_node = prev_node->next;
            }
            preburst_pool_poison(ptr, ((u8 *)&prev_node->next + prev_node->remaining_size) - ptr_u8);
        }
#endif
    }
    #undef ptr_heap
    #undef heap_ptr
}
