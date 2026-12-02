// SPDX-License-Identifier: GPL-3.0-or-later
// The marks of the game's pools, THeap's, for AddressSanitizer (seam/preburst_seam.h, The heap): what THeap's two
// overrides call in a build with it, and nothing in any other build. The unit reaches the sanitizer's runtime alone, so
// each program that links THeap links it: the game, and the network's test, which links THeap without the game's heap
// seam. And the marks of a relocatable file's gaps, which the file's relocator calls.
#include "preburst_seam.h"

#ifdef PREBURST_POOL_MARKS
#include <sanitizer/asan_interface.h>
#include <sonar/endian.h>

#include <stdio.h>
#include <string.h>

void preburst_pool_poison(const void* at, uintptr_t size) { ASAN_POISON_MEMORY_REGION(at, size); }

void preburst_pool_unpoison(const void* at, uintptr_t size) { ASAN_UNPOISON_MEMORY_REGION(at, size); }

int preburst_pool_is_poisoned(const void* at) { return __asan_address_is_poisoned(at); }

static uint32_t bad_frees;
static int bad_free_reports = 1;
// Eight bytes nothing may read, poisoned at the first bad free: the read of them below is the report.
static _Alignas(8) volatile unsigned char bad_free_mark[8];

void preburst_pool_bad_free(const void* pool, const void* block) {
    bad_frees++;
    if (!bad_free_reports)
        return;
    fprintf(stderr, "preburst: THeap %p: free of %p, which is no live block of it\n", pool, block);
    ASAN_POISON_MEMORY_REGION(bad_free_mark, sizeof bad_free_mark);
    (void)bad_free_mark[0];
}

uint32_t preburst_pool_bad_frees(void) { return bad_frees; }

void preburst_pool_report_bad_frees(int report) { bad_free_reports = report; }

uint32_t preburst_rel_gaps_poison(const void* data, uintptr_t size) {
    // The trailer's last 12 bytes, pad_14: the importer's mark, the table's offset in the file and its count of
    // {offset in the data, size} pairs, in the host's order (importer/relocs.cpp, write_inline), read by the host's
    // loads of them.
    const unsigned char* file = data;
    uint32_t at, count, i;
    if (size < 32 || memcmp(file + size - 12, "gaps", 4) != 0)
        return 0;
    at = sl_load_le32(file + size - 8);
    count = sl_load_le32(file + size - 4);
    if (at > size - 32 || (size - 32 - at) / 8 < count) {
        fprintf(stderr, "preburst: a relocatable file's table of %u gaps at byte %u is not inside its %lu bytes\n",
                (unsigned)count, (unsigned)at, (unsigned long)size);
        return 0;
    }
    for (i = 0; i < count; i++) {
        const uint32_t offset = sl_load_le32(file + at + 8 * (uintptr_t)i);
        const uint32_t bytes = sl_load_le32(file + at + 8 * (uintptr_t)i + 4);
        if (offset > at || at - offset < bytes) {
            fprintf(stderr, "preburst: a relocatable file's gap %u, %u bytes at byte %u, is not inside its data\n",
                    (unsigned)i, (unsigned)bytes, (unsigned)offset);
            return i;
        }
        ASAN_POISON_MEMORY_REGION(file + offset, bytes);
    }
    return count;
}
#endif
