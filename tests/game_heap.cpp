// The game's global operator new and delete, and new[] and delete[], with the port's overrides, on the seam that picks
// a block's heap (seam/heap.c): a game thread's blocks before the game's heap exists and once it does, a host thread's
// and those inside a host scope, each freed on the other kind of thread back to the heap it came from, and a delete of
// null; and a THeap pool's blocks, given as zeros whatever its earlier blocks left (override/THeap_heap_alloc.cpp), the
// title's background made in one with its frame where the console's starts
// (override/TTitleBackground_TTitleBackground.cpp), at the addresses and with the room the game's arithmetic gives in
// every build, and, in a build with AddressSanitizer, with each byte's mark as THeap's two overrides set them
// (seam/preburst_seam.h, The heap): the headers, the free nodes and a block's bytes past the size asked for poisoned, a
// block's own bytes not, and a free of what is no live block counted. The game's heap is the system heap the game's
// boot makes (init_system_heap_and_global_allocator, as SystemBootInit.cpp calls it), with its allocator counted. The
// SDK's heap is not thread-safe, as on the console, so a host thread here frees a game block only while the game's
// thread waits.
#include "types.h"
#include "pso/system/AllocatorCallbacks.h"
#include "pso/system/THeap.h"
#include "pso/system/memory.h"
#include "pso/render/render_util.h"
#include "pso/ui/frontend/TTitleBackground.h"
#include <dolphin/os.h>
#include <dolphin/os/OSAlloc.h>
#include <dolphin/os/OSArena.h>

#include <sonar/alloc.h>
#include <sonar/kit/dolphin_os/dolphin_os.h>
#include <sonar/kit/dolphin_sdk/dolphin_sdk.h>
#include <sonar/os.h>
#include <sonar/sonar.h>

#include "preburst_seam.h"

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <new>
#include <thread>

namespace {

int failures = 0;

void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++failures;
        std::printf("game_heap.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(x) check((x), #x, __LINE__)

// The system heap's functions, counted: how many blocks the game's heap gave and took back.
int allocated = 0;
int released = 0;
void* counted_allocate(u32 size) {
    allocated++;
    return sys_alloc(size);
}
void counted_release(void* p) {
    released++;
    free_to_sys_heap(p);
}
void* counted_allocate_zeroed(s32 count, s32 size) {
    allocated++;
    return sys_calloc(count, size);
}
const AllocatorCallbacks counted_heap = {counted_allocate, counted_release, counted_allocate_zeroed, sys_heap_realloc};

// Whether `block` lies in the console's main memory, where the game's heap is.
bool in_main(const void* block) {
    const unsigned char* base = static_cast<const unsigned char*>(sl_dolphin_os_memory_base());
    const unsigned char* at = static_cast<const unsigned char*>(block);
    return base != nullptr && at >= base && static_cast<size_t>(at - base) < sl_dolphin_os_memory_size();
}

// Runs fn on a thread that is not a game thread, while this one waits. The thread's own state is made in a host scope,
// so the counts are the test's blocks alone.
template <class Fn>
void on_host_thread(Fn fn) {
    sl_mem_host_scope_begin();
    std::thread thread(fn);
    sl_mem_host_scope_end();
    thread.join();
}

// A game thread's blocks before the game's heap exists, from the host's heap, freed there.
void before_the_heap() {
    void* block = ::operator new(24);
    void* array = ::operator new[](0);
    CHECK(block != nullptr && !in_main(block));
    CHECK(array != nullptr && !in_main(array));
    ::operator delete(block);
    ::operator delete[](array);
    CHECK(allocated == 0 && released == 0);
}

// Once the heap exists: a game thread's blocks from it, a host thread's and those inside a host scope from the host's,
// each freed on the other kind of thread back to its own.
void with_the_heap() {
    void* game_block = ::operator new(40);
    void* game_array = ::operator new[](40);
    CHECK(in_main(game_block) && in_main(game_array));
    CHECK(allocated == 2);

    void* host_block = nullptr;
    void* host_array = nullptr;
    on_host_thread([&] {
        host_block = ::operator new(40);
        host_array = ::operator new[](40);
        // The game's blocks, freed by a host thread, back to the game's heap.
        ::operator delete(game_block);
        ::operator delete[](game_array);
    });
    CHECK(host_block != nullptr && !in_main(host_block));
    CHECK(host_array != nullptr && !in_main(host_array));
    CHECK(allocated == 2 && released == 2);

    // The host thread's blocks, freed by the game's thread, back to the host's heap.
    ::operator delete(host_block);
    ::operator delete[](host_array);
    CHECK(released == 2);

    // Inside a host scope, the game's thread takes the host's heap; outside it, the game's frees them by where they
    // lie.
    sl_mem_host_scope_begin();
    void* scoped_block = ::operator new(16);
    void* scoped_array = ::operator new[](16);
    sl_mem_host_scope_end();
    CHECK(!in_main(scoped_block) && !in_main(scoped_array));
    CHECK(allocated == 2);
    ::operator delete(scoped_block);
    ::operator delete[](scoped_array);
    CHECK(released == 2);

    // A delete of null does nothing, on either kind of thread.
    ::operator delete(nullptr);
    ::operator delete[](nullptr);
    on_host_thread([] {
        ::operator delete(nullptr);
        ::operator delete[](nullptr);
    });
    CHECK(released == 2);
}

// A THeap pool on the game's heap, filled with blocks the test dirties and frees, then filled again: each block of the
// second fill lies on the first's bytes and is all zeros.
void pool_blocks_are_zeros() {
    constexpr size_t block_size = 72; // TTitleBackground's on the host, whose frame the title's pulse reads
    constexpr int most = 64;
    THeap* pool = new THeap(0x800, 16);
    CHECK(pool != nullptr && pool->heap_nodes != nullptr);
    if (pool == nullptr || pool->heap_nodes == nullptr)
        return;
    void* blocks[most];
    int count = 0;
    while (count < most && (blocks[count] = pool->heap_alloc(block_size)) != nullptr)
        std::memset(blocks[count++], 0xA5, block_size);
    CHECK(count > 1 && count < most);
    for (int i = 0; i < count; ++i)
        pool->heap_free(blocks[i]);
    int again = 0;
    bool zeros = true;
    while (again < most && (blocks[again] = pool->heap_alloc(block_size)) != nullptr) {
        const unsigned char* at = static_cast<const unsigned char*>(blocks[again++]);
        for (size_t i = 0; i < block_size; ++i)
            zeros = zeros && at[i] == 0;
    }
    CHECK(again == count);
    CHECK(zeros);
    delete pool;
}

// The title's background made in the objects' pool, as the title scene makes it: its constructor leaves its frame to
// the block, which the port's pools give as zeros, and starts it where the console's stale word does, negative
// (override/TTitleBackground_TTitleBackground.cpp). Over the console's title, 3888 ticks of Dolphin's, its pulse
// (frame % 300 from 150 to 170) never draws and its rings keep their color; from a zero the magic circle flashed white
// at the title's tick 150 and every 300 after.
void title_frame_as_the_console() {
    THeap* const pool = new THeap(0x800, 16);
    CHECK(pool != nullptr && pool->heap_nodes != nullptr);
    if (pool == nullptr || pool->heap_nodes == nullptr)
        return;
    THeap* const objects = obj_heap;
    obj_heap = pool;
    TTitleBackground* const title = new TTitleBackground(nullptr);
    CHECK(title != nullptr);
    if (title != nullptr) {
        CHECK(title->frame < 0);
        const u32 teal = calc_pulse_flash_color(0, 0x58, 0x73, -1, 300, 150, 165, 180);
        int pulses = 0;
        int flashes = 0;
        for (int tick = 0; tick < 3888; ++tick) {
            const s32 n = title->frame % 300;
            pulses += n >= 150 && n <= 170 ? 1 : 0;
            flashes += calc_pulse_flash_color(0, 0x58, 0x73, title->frame, 300, 150, 165, 180) != teal ? 1 : 0;
            title->run_task();
        }
        CHECK(pulses == 0);
        CHECK(flashes == 0);
        delete title;
    }
    obj_heap = objects;
    delete pool;
}

// How many of the size bytes at `at` AddressSanitizer holds poisoned: 0 in a build without it.
size_t poisoned(const u8* at, size_t size) {
    size_t count = 0;
#ifdef PREBURST_POOL_MARKS
    for (size_t i = 0; i < size; ++i)
        count += preburst_pool_is_poisoned(at + i) != 0 ? 1 : 0;
#else
    (void)at;
    (void)size;
#endif
    return count;
}

// Whether a build with AddressSanitizer holds exactly `marked` of the size bytes at `at` poisoned; true in a build
// without it, which has no marks.
bool marks(const u8* at, size_t size, size_t marked) {
#ifdef PREBURST_POOL_MARKS
    return poisoned(at, size) == marked;
#else
    (void)at;
    (void)size;
    (void)marked;
    return true;
#endif
}

// A pool of one alignment, block by block: each block lies where the game's arithmetic puts it, the node after the
// last one's and the block after its header, in every build, so a sanitized run's addresses and room are any run's.
// In a build with AddressSanitizer each byte also has its mark: the pool's header, each block's header, the free
// nodes and a block's bytes past the size asked for are poisoned, a block's own bytes are not, a freed block is
// poisoned whole, and a block that takes a freed one's place is addressable for its own size alone.
void pool_layout_and_marks(size_t align) {
    constexpr size_t header = sizeof(THeap::heap_node);
    constexpr size_t pool_size = 0x1000;
    static const size_t sizes[] = {0, 1, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65, 100, 200};
    constexpr int count = static_cast<int>(sizeof sizes / sizeof sizes[0]);
    constexpr int mid = 8;
    THeap* pool = new THeap(pool_size, static_cast<int>(align));
    CHECK(pool != nullptr && pool->heap_nodes != nullptr);
    if (pool == nullptr || pool->heap_nodes == nullptr)
        return;
    u8* base = reinterpret_cast<u8*>(pool->heap_nodes);
    // The constructor's nodes lie in a block the system heap gave: no mark before the first allocation.
    CHECK(marks(base, pool_size, 0));
    u8* blocks[count];
    size_t nodes[count];
    u8* next = base + header;
    bool placed = true;
    for (int i = 0; i < count && placed; ++i) {
        const size_t size = sizes[i];
        nodes[i] = (header - 1 + align + size) & ~(align - 1);
        blocks[i] = static_cast<u8*>(pool->heap_alloc(size));
        placed = blocks[i] == next + header;
        CHECK(placed);
        if (!placed)
            break;
        CHECK(marks(next, header, header));
        CHECK(marks(blocks[i], size, 0));
        CHECK(marks(blocks[i] + size, nodes[i] - header - size, nodes[i] - header - size));
        std::memset(blocks[i], 0xA5, size);
        next += nodes[i];
    }
    if (!placed) {
        delete pool;
        return;
    }
    // The pool's own header, the free node after the last block, to the pool's end, and each block as it was given.
    const size_t rest = static_cast<size_t>(base + pool_size - next);
    CHECK(marks(base, header, header));
    CHECK(marks(next, rest, rest));
    for (int i = 0; i < count; ++i) {
        CHECK(marks(blocks[i] - header, header, header));
        CHECK(marks(blocks[i], size_t{sizes[i]}, 0));
        CHECK(marks(blocks[i] + sizes[i], nodes[i] - header - sizes[i], nodes[i] - header - sizes[i]));
    }

    // A freed block is poisoned whole, and the blocks beside it keep their bytes.
    pool->heap_free(blocks[mid]);
    CHECK(marks(blocks[mid] - header, nodes[mid], nodes[mid]));
    CHECK(marks(blocks[mid - 1], sizes[mid - 1], 0));
    CHECK(marks(blocks[mid + 1], sizes[mid + 1], 0));
    // A smaller block takes its place, at its address: addressable for its 3 bytes, the freed block's other bytes
    // still poisoned.
    u8* small = static_cast<u8*>(pool->heap_alloc(3));
    CHECK(small == blocks[mid]);
    if (small == blocks[mid]) {
        CHECK(marks(small - header, header, header));
        CHECK(marks(small, 3, 0));
        CHECK(marks(small + 3, nodes[mid] - header - 3, nodes[mid] - header - 3));
        small[0] = small[2] = 0x5A;
        pool->heap_free(small);
    }
    // Freed neighbors join into one free node, all of it poisoned, and a block over the three is addressable for
    // its size alone.
    pool->heap_free(blocks[mid + 1]);
    pool->heap_free(blocks[mid - 1]);
    const size_t joined = nodes[mid - 1] + nodes[mid] + nodes[mid + 1];
    CHECK(marks(blocks[mid - 1] - header, joined, joined));
    const size_t wide_size = joined - header - 5;
    u8* wide = static_cast<u8*>(pool->heap_alloc(wide_size));
    CHECK(wide == blocks[mid - 1]);
    if (wide == blocks[mid - 1]) {
        CHECK(marks(wide - header, header, header));
        CHECK(marks(wide, wide_size, 0));
        CHECK(marks(wide + wide_size, 5, 5));
        CHECK(marks(blocks[mid + 2] - header, header, header));
        std::memset(wide, 0xA5, wide_size);
        pool->heap_free(wide);
    }
    // With every block freed the pool is one free node again, as large as at first: a block of all its room fits,
    // and one byte more does not. Its free is one with no free node left where the block takes the node whole.
    for (int i = 0; i < count; ++i) {
        if (i < mid - 1 || i > mid + 1)
            pool->heap_free(blocks[i]);
    }
    CHECK(marks(base, pool_size, pool_size));
    const size_t room = ((pool_size - header) & ~(align - 1)) - header;
    CHECK(pool->heap_alloc(room + 1) == nullptr);
    u8* whole = static_cast<u8*>(pool->heap_alloc(room));
    CHECK(whole == base + 2 * header);
    if (whole != nullptr) {
        CHECK(marks(whole, room, 0));
        pool->heap_free(whole);
    }
    CHECK(marks(base, pool_size, pool_size));
    // A pool that goes gives its block back to the system heap, which poisons it; a new pool starts with no mark.
    delete pool;
    CHECK(marks(base, pool_size, pool_size));
    THeap* second = new THeap(pool_size, static_cast<int>(align));
    CHECK(second != nullptr && second->heap_nodes != nullptr);
    if (second == nullptr || second->heap_nodes == nullptr)
        return;
    u8* second_base = reinterpret_cast<u8*>(second->heap_nodes);
    CHECK(marks(second_base, pool_size, 0));
    u8* first = static_cast<u8*>(second->heap_alloc(24));
    CHECK(first == second_base + 2 * header);
    CHECK(marks(second_base, 2 * header, 2 * header));
    CHECK(marks(first, 24, 0));
    second->heap_free(first);
    CHECK(marks(second_base, pool_size, pool_size));
    delete second;
}

// The end of a pool's list (override/THeap_heap_free.cpp). Where a header and the alignment leave the last free node
// a whole number of blocks, as the host's 16 bytes do at alignments 8 and 16, a block that fits it exactly takes it
// whole, and the list ends below the blocks after its last free node: the free of one makes it the last free node, it
// can be taken again, and it joins the free nodes before it. Where they leave it bytes no block takes, as the
// console's 8 bytes do at alignments 16 and 32 and the host's 16 at 32, no block of that room exists.
void pool_last_node_taken(size_t align) {
    constexpr size_t header = sizeof(THeap::heap_node);
    constexpr size_t pool_size = 0x400;
    THeap* pool = new THeap(pool_size, static_cast<int>(align));
    CHECK(pool != nullptr && pool->heap_nodes != nullptr);
    if (pool == nullptr || pool->heap_nodes == nullptr)
        return;
    u8* base = reinterpret_cast<u8*>(pool->heap_nodes);
    const size_t node = (header - 1 + align + 40) & ~(align - 1);
    const size_t rest = pool_size - header - 2 * node;
    u8* low = static_cast<u8*>(pool->heap_alloc(40));
    u8* mid = static_cast<u8*>(pool->heap_alloc(40));
    CHECK(low == base + 2 * header);
    CHECK(mid == low + node);
    u8* high = static_cast<u8*>(pool->heap_alloc(rest - header));
    if (rest % align != 0) {
        CHECK(high == nullptr);
        high = static_cast<u8*>(pool->heap_alloc(rest - header - align));
    }
    CHECK(high == mid + node);
    if (low != nullptr && mid != nullptr && high != nullptr) {
        // One free node before the block and none after it, then none at all.
        pool->heap_free(low);
        pool->heap_free(high);
        CHECK(marks(high - header, rest, rest));
        CHECK(pool->heap_alloc(rest - header - (rest % align != 0 ? align : 0)) == high);
        CHECK(pool->heap_alloc(40) == low);
        pool->heap_free(high);
        pool->heap_free(low);
        pool->heap_free(mid);
        CHECK(marks(base, pool_size, pool_size));
        CHECK(pool->heap_alloc(2 * node - header + 1) == low);
        pool->heap_free(low);
    }
    delete pool;
}

#ifdef PREBURST_POOL_MARKS
// The frees that are no live block's, which a build with AddressSanitizer hands the seam before the game's lines break
// the list as in any build: a block freed twice, a block freed again inside the free node it joined, and a pointer
// into a live block. The seam counts each; its reports are held, as these are meant. Each pool goes after its bad
// free, its list no longer the game's.
void pool_bad_frees() {
    preburst_pool_report_bad_frees(0);
    uint32_t bad = preburst_pool_bad_frees();
    for (int which = 0; which < 3; ++which) {
        THeap* pool = new THeap(0x400, 16);
        CHECK(pool != nullptr && pool->heap_nodes != nullptr);
        if (pool == nullptr || pool->heap_nodes == nullptr)
            break;
        u8* a = static_cast<u8*>(pool->heap_alloc(40));
        u8* b = static_cast<u8*>(pool->heap_alloc(40));
        u8* c = static_cast<u8*>(pool->heap_alloc(40));
        CHECK(a != nullptr && b != nullptr && c != nullptr);
        if (which == 0) {
            pool->heap_free(b);
            CHECK(preburst_pool_bad_frees() == bad);
            pool->heap_free(b);
        } else if (which == 1) {
            pool->heap_free(a);
            pool->heap_free(b);
            CHECK(preburst_pool_bad_frees() == bad);
            pool->heap_free(b);
        } else {
            pool->heap_free(a);
            CHECK(preburst_pool_bad_frees() == bad);
            pool->heap_free(c + 16);
        }
        CHECK(preburst_pool_bad_frees() == bad + 1);
        bad = preburst_pool_bad_frees();
        delete pool;
    }
    preburst_pool_report_bad_frees(1);
}
#endif

} // namespace

int preburst_check_heap() {
    sl_init_desc init{};
    init.log_level = SL_LOG_OFF;
    init.flags = SL_INIT_NO_LOG_FILE;
    CHECK(sl_init(&init) == SL_OK);
    sl_os_desc os{};
    CHECK(sl_os_start(&os) == SL_OK);
    // This thread is the game's, as the port's "main" is.
    sl_os_thread_desc main_thread{};
    main_thread.name = "main";
    sl_os_thread self{};
    CHECK(sl_os_thread_attach(&main_thread, &self) == SL_OK);
    sl_dolphin_sdk_desc sdk{};
    CHECK(sl_dolphin_sdk_init(&sdk) == SL_OK);
    if (failures == 0) {
        OSInit();
        before_the_heap();
        // The system heap on the arena, as the game's boot makes it, then counted.
        void* lo = OSGetArenaLo();
        u8* hi = static_cast<u8*>(OSGetArenaHi());
        u8* start = static_cast<u8*>(OSInitAlloc(lo, hi, 1));
        init_system_heap_and_global_allocator(start, static_cast<s32>(hi - start));
        CHECK(global_allocator != nullptr);
        global_allocator = &counted_heap;
        with_the_heap();
        pool_blocks_are_zeros();
        title_frame_as_the_console();
        pool_layout_and_marks(8);
        pool_layout_and_marks(16);
        pool_layout_and_marks(32);
        pool_last_node_taken(8);
        pool_last_node_taken(16);
        pool_last_node_taken(32);
#ifdef PREBURST_POOL_MARKS
        pool_bad_frees();
#endif
    }
    sl_dolphin_sdk_shutdown();
    sl_os_thread_exit(nullptr);
    sl_os_stop();
    sl_shutdown();
    if (failures != 0)
        std::printf("preburst_heap: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
