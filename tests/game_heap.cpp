// The game's global operator new and delete, and new[] and delete[], with the port's overrides, on the seam that picks
// a block's heap (seam/heap.c): a game thread's blocks before the game's heap exists and once it does, a host thread's
// and those inside a host scope, each freed on the other kind of thread back to the heap it came from, and a delete of
// null; and a THeap pool's blocks, given as zeros whatever its earlier blocks left (override/THeap_heap_alloc.cpp).
// The game's heap is the system heap the game's boot makes (init_system_heap_and_global_allocator, as
// SystemBootInit.cpp calls it), with its allocator counted. The SDK's heap is not thread-safe, as on the console, so a
// host thread here frees a game block only while the game's thread waits.
#include "types.h"
#include "pso/system/AllocatorCallbacks.h"
#include "pso/system/THeap.h"
#include "pso/system/memory.h"
#include <dolphin/os.h>
#include <dolphin/os/OSAlloc.h>
#include <dolphin/os/OSArena.h>

#include <sonar/alloc.h>
#include <sonar/kit/dolphin_os/dolphin_os.h>
#include <sonar/kit/dolphin_sdk/dolphin_sdk.h>
#include <sonar/os.h>
#include <sonar/sonar.h>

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
    }
    sl_dolphin_sdk_shutdown();
    sl_os_thread_exit(nullptr);
    sl_os_stop();
    sl_shutdown();
    if (failures != 0)
        std::printf("preburst_heap: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
