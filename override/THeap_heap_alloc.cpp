// sonar-override: psov3 .text:0x80141140 portability
// THeap's blocks, which the game's pools hand out (every TObject's, the items', the particles', the set rows' and
// others), given as zeros. The game's leaves a block holding what the object before it left there, and some
// constructors leave a member to it: TTitleBackground's leaves frame, which the title's pulse reads
// (TTitleBackground.cpp). On the console those bytes are the same on every run; on the host they hold the earlier
// objects' pointers, host addresses that differ from run to run, so the title drew its pulse at a different frame each
// run. Everything else is the game's. Nothing in the decompilation retires it: the console's stale bytes are not the
// host's, whatever the game's code.
#include <string.h>

void *THeap::heap_alloc(size_t size) {
    heap_node *prev_node = heap_nodes;
    heap_node *node;
    heap_node *tmp;

    u32 node_size = (sizeof(heap_node) - 1) + align + size;
    node_size &= -align;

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
            memset(node + 1, 0, node_size - sizeof(heap_node));
            return node + 1;
        }
    }
    return NULL;
}
