// sonar-override: psov3 .text:0x80141208 portability
// THeap's constructor, its arena laid for the console's count (seam/preburst_seam.h, The heap): the game's
// lines, with PREBURST_POOL_SCALE of the host's bytes for each of the size's, and the first free node's room the size
// less the console's header of PREBURST_POOL_NODE bytes, as on the console. override/THeap_heap_alloc.cpp counts each
// block in the console's bytes and override/THeap_heap_free.cpp joins its nodes so, which lays each node at its console
// offset scaled: a node's header is the console's 8 bytes scaled, the host's pointer and size_t. Where the pools
// counted the host's larger records, the objects' pool refused the enemies and the particles the console made. On a
// host of 4-byte pointers the scale is 1 and every line is the game's.
//
// Nothing in the decompilation retires it: a matching decompilation keeps the console's count of the bytes it asks
// for, which the host asks for in its own sizes.
#include "preburst_seam.h"
#include <string.h>

static_assert(sizeof(THeap::heap_node) == PREBURST_POOL_NODE * PREBURST_POOL_SCALE,
              "a pool's node header is the console's scaled");

THeap::THeap(size_t size, int alignment) {
#if defined(__DREAMCAST__)
    heap_nodes = NULL;
    pad_04 = size;
    align = alignment;
    pad_0C = 0;
    pad_10 = 0;
#else
    pad_0C = 0;
    pad_10 = 0;
    align = alignment;
    heap_nodes = (heap_node *)xmalloc(size * PREBURST_POOL_SCALE);
    if (heap_nodes != NULL) {
        heap_node *tmp_node;
        heap_node *next_tmp_node;

        memset(heap_nodes, 0, size * PREBURST_POOL_SCALE);

        tmp_node = heap_nodes;
        next_tmp_node = &tmp_node[1];
        tmp_node->next = next_tmp_node;

        heap_nodes->remaining_size = 0;

        next_tmp_node->next = NULL;
        next_tmp_node->remaining_size = size - PREBURST_POOL_NODE;
    }
#endif
}
