// SPDX-License-Identifier: GPL-3.0-or-later
// The floors' set rows from the console's stride to the host's. A set file and a quest's set records hold rows as the
// console's game kept them live: the fields, then a 32-bit pointer slot the game fills once it builds the row's object
// or enemy (FloorObjectSetRow, EnemySetRecord, pso/map/FloorPopulation.h). The host's pointer is wider and aligned, so
// the host's row is longer, and the game's readers (step 16b's E3 overrides) step the console's rows into host rows
// here before they swap and number them.
#include "preburst_seam.h"

#include <stddef.h>
#include <string.h>

void preburst_set_rows_step(void* host, const void* console, int32_t count, int32_t fields, int32_t host_stride) {
    const size_t console_stride = (size_t)fields + 4;
    unsigned char* to = (unsigned char*)host;
    const unsigned char* from = (const unsigned char*)console;
    int32_t i;
    for (i = 0; i < count; ++i) {
        memcpy(to, from, (size_t)fields);
        memset(to + fields, 0, (size_t)host_stride - (size_t)fields);
        to += host_stride;
        from += console_stride;
    }
}
