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
//
// The pool counts the console's bytes (seam/preburst_seam.h, The heap; override/THeap_THeap.cpp lays its arena): a
// block's node is the console's, its size the console's size of the record, which the layout pass says before each
// allocation of a record the host sizes otherwise and sonarlib's sl_mem_console_size reads, and its header the
// console's 8 bytes, so the pool takes the blocks the console's took and refuses those it refused. The node lies at its
// console offset scaled, PREBURST_POOL_SCALE of the host's bytes for each of the console's, which leaves the host's
// record room. A size said is forgotten once the block is given, before the record's constructor allocates its own; a
// pool that refuses leaves it said, for the particles' pool that TParticle's operator new tries next. sonarlib checks
// the record against its slot: one the host sizes past the scale is counted at the fewest bytes whose slot holds it,
// logged and counted (sl_mem_console_size_overruns), never written past its node. Nothing in the decompilation retires
// these lines either: a matching decompilation counts the host's sizes on the host.
#include "preburst_seam.h"
#include <sonar/mem.h>
#include <string.h>

PREBURST_POOL_HEADERS void *THeap::heap_alloc(size_t size) {
    heap_node *prev_node = heap_nodes;
    heap_node *node;
    heap_node *tmp;

    const size_t console = sl_mem_console_size(size, PREBURST_POOL_SCALE);
    u32 node_size = (PREBURST_POOL_NODE - 1) + align + console;
    node_size &= -align;
    // The node's bytes on the host, its header and the record's room.
    const size_t node_bytes = (size_t)node_size * PREBURST_POOL_SCALE;

#ifdef PREBURST_POOL_MARKS
    // The pool's first allocation: the constructor's nodes lie in a block the system heap gave as addressable.
    if (prev_node != NULL && !preburst_pool_is_poisoned(prev_node)) {
        preburst_pool_poison(prev_node, sizeof(heap_node));
        for (node = prev_node->next; node != NULL; node = node->next) {
            preburst_pool_poison(node, node->remaining_size * PREBURST_POOL_SCALE);
        }
    }
#endif

    for (; node = prev_node->next, node != NULL; prev_node = node) {
        if (node->remaining_size >= node_size) {
            if (node_size == node->remaining_size) {
                prev_node->next = node->next;
            } else {
                const u8 *next_u8 = (u8 *)&node->next;
                tmp = (heap_node *)&next_u8[node_bytes];

                tmp->next = node->next;
                tmp->remaining_size = node->remaining_size - node_size;

                node->remaining_size = node_size;
                prev_node->next = tmp;
            }
            sl_mem_console_size_done();
#ifdef PREBURST_POOL_MARKS
            preburst_pool_unpoison(node + 1, node_bytes - sizeof(heap_node));
#endif
            memset(node + 1, 0, node_bytes - sizeof(heap_node));
            preburst_distance_block(node + 1, size);
#ifdef PREBURST_POOL_MARKS
            preburst_pool_poison((u8 *)(node + 1) + size, node_bytes - sizeof(heap_node) - size);
#endif
            return node + 1;
        }
    }
    return NULL;
}
