// sonar-override: psov3 .text:0x80141140 portability
// THeap's blocks, which the game's pools hand out (every TObject's, the items', the particles', the set rows' and
// others), given as zeros. The game's leaves a block holding what the object before it left there, and some
// constructors leave a member to it: TTitleBackground's leaves frame, which the title's pulse reads
// (TTitleBackground.cpp). On the console those bytes are the same on every run; on the host they hold the earlier
// objects' pointers, host addresses that differ from run to run, so the title drew its pulse at a different frame each
// run; the console's word, which never draws it, is TTitleBackground_TTitleBackground.cpp's. Everything else is the
// game's. Nothing in the decompilation retires it: the console's stale bytes are not the host's, whatever the game's
// code.
//
// Each block taken is told to the draw distance's seam (seam/preburst_seam.h, The draw distance), which puts back a
// pool object an enhancement drew for the drawing: the bytes asked for, the object's, not the ones its node rounds up
// to, which the sanitizer's marks below leave poisoned. Nothing in the decompilation retires that line: the hook is the
// port's enhancement.
//
// In a build with AddressSanitizer (./preburst sanitize) it also marks the pool for it (seam/preburst_seam.h, The
// heap), as sonarlib's dolphin_sdk kit marks the system heap the pool lies in: the pool at its first allocation, its
// header and its free nodes poisoned, and each block, addressable for the bytes asked for and no more, its header and
// the bytes its node rounds up to left poisoned. The nodes, their addresses and their sizes are those of any build,
// and without the sanitizer the lines are not compiled. Nothing in the decompilation retires that part either: the
// marks are the host's sanitizer's, which a matching decompilation cannot carry.
#include "preburst_seam.h"
#include <string.h>

PREBURST_POOL_HEADERS void *THeap::heap_alloc(size_t size) {
    heap_node *prev_node = heap_nodes;
    heap_node *node;
    heap_node *tmp;

    u32 node_size = (sizeof(heap_node) - 1) + align + size;
    node_size &= -align;

#ifdef PREBURST_POOL_MARKS
    // The pool's first allocation: the constructor's nodes lie in a block the system heap gave as addressable.
    if (prev_node != NULL && !preburst_pool_is_poisoned(prev_node)) {
        preburst_pool_poison(prev_node, sizeof(heap_node));
        for (node = prev_node->next; node != NULL; node = node->next) {
            preburst_pool_poison(node, node->remaining_size);
        }
    }
#endif

    for (; node = prev_node->next, node != NULL; prev_node = node) {
        if (node->remaining_size >= node_size) {
            if (node_size == node->remaining_size) {
                prev_node->next = node->next;
            } else {
                const u8 *next_u8 = (u8 *)&node->next;
                tmp = (heap_node *)&next_u8[node_size];

                tmp->next = node->next;
                tmp->remaining_size = node->remaining_size - node_size;

                node->remaining_size = node_size;
                prev_node->next = tmp;
            }
#ifdef PREBURST_POOL_MARKS
            preburst_pool_unpoison(node + 1, node_size - sizeof(heap_node));
#endif
            memset(node + 1, 0, node_size - sizeof(heap_node));
            preburst_distance_block(node + 1, size);
#ifdef PREBURST_POOL_MARKS
            preburst_pool_poison((u8 *)(node + 1) + size, node_size - sizeof(heap_node) - size);
#endif
            return node + 1;
        }
    }
    return NULL;
}
