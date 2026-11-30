// SPDX-License-Identifier: GPL-3.0-or-later
// The census of GX's state stubs: each call of a stub of GX's view and draw state (seam/gx_stubs.c) that sets other
// state than the draws' state holds (seam/screen.c), by its caller, and whether a draw on the seams read that state
// before it was set again (preburst_seam.h, "The census of GX's state").
//
// Each family keeps the value the draws' state holds, which its setters (preburst_draw_*) hand here with a NULL
// caller, and GX's position matrices by slot. A stub's call of another value is pending until a setter or a stub's
// call of the held value sets the family again; a draw on the seams that reads the family meanwhile is the call's
// leak, counted once a call. GXSetColorUpdate's calls are counted by caller, never pending: no draw on the seams reads
// it.
#include <dolphin/gx.h>

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "preburst_seam.h"

enum { families = PREBURST_GX_CENSUS_FAMILIES, callers_kept = 256, slots_kept = 22 };

static const char* const family_names[families] = {"viewport", "scissor", "offset",      "projection",
                                                   "position", "depth",   "early_depth", "blend",
                                                   "alpha",    "cull",    "color_update"};

// A family's value, its arguments in GX's own values; the parts a family has not are 0.
typedef struct value {
    float f[16];
    int32_t i[5];
} value;

// The values the draws' state starts with, GXInit's (seam/screen.c).
static value held[families] = {
    [PREBURST_GX_CENSUS_VIEWPORT] = {.f = {0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f}},
    [PREBURST_GX_CENSUS_SCISSOR] = {.i = {0, 0, 640, 480}},
    [PREBURST_GX_CENSUS_PROJECTION] = {.f = {1.0f, 0, 1.0f, 0, 1.0f, 0}, .i = {1}}, // the identity's six, orthographic
    [PREBURST_GX_CENSUS_POSITION] = {.f = {1.0f, 0, 0, 0, 0, 1.0f, 0, 0, 0, 0, 1.0f, 0}},
    [PREBURST_GX_CENSUS_DEPTH] = {.i = {1, GX_LEQUAL, 1}},
    [PREBURST_GX_CENSUS_EARLY_DEPTH] = {.i = {1}},
    [PREBURST_GX_CENSUS_BLEND] = {.i = {GX_BM_NONE, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR}},
    [PREBURST_GX_CENSUS_ALPHA] = {.i = {GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0}},
    [PREBURST_GX_CENSUS_CULL] = {.i = {GX_CULL_BACK}},
};

static const value held_identity = {.f = {1.0f, 0, 0, 0, 0, 1.0f, 0, 0, 0, 0, 1.0f, 0}};

// A caller of one family's stub: caller 0, the entry is free.
typedef struct caller_entry {
    uintptr_t caller;
    uint32_t family;
    uint64_t calls, changes, leaks, first_frame, last_frame;
    uintptr_t reader; // where a draw on the seams first read a call of it that was pending
} caller_entry;

static caller_entry callers[callers_kept];
static uint64_t callers_over;           // calls from callers past the table's room
static uint64_t frames;                 // the frames ended (preburst_gx_census_frame_end)
static uint32_t pending;                // a family's bit: a stub's call of another value is pending
static uint32_t leaked;                 // a family's bit: a draw read the pending call's state
static int32_t pending_entry[families]; // the pending call's caller, -1 for one past the table's room
static preburst_gx_census_counts counts;

// GX's position matrices by slot (GXLoadPosMtxImm's id / 3), those loaded (a bit a slot; the others hold the
// identity, as GXInit loads it), and the current one.
static value slots[slots_kept];
static uint32_t slots_loaded;
static uint32_t current_slot;

static caller_entry* entry_of(uint32_t family, const void* caller) {
    const uintptr_t key = (uintptr_t)caller;
    uint32_t i = (uint32_t)((key >> 2) ^ (key >> 11) ^ family) & (callers_kept - 1);
    for (uint32_t n = 0; n < callers_kept; n++, i = (i + 1) & (callers_kept - 1)) {
        caller_entry* e = &callers[i];
        if (e->caller == key && e->family == family)
            return e;
        if (e->caller == 0) {
            *e = (caller_entry){.caller = key, .family = family, .first_frame = frames};
            return e;
        }
    }
    return NULL;
}

// A setter of the draws' state (caller NULL) or a stub's call set family to v.
static void set(uint32_t family, const value* v, const void* caller) {
    const uint32_t bit = 1u << family;
    const int changed = memcmp(v, &held[family], sizeof *v) != 0;
    if (caller == NULL) {
        held[family] = *v;
        pending &= ~bit;
        return;
    }
    counts.calls[family]++;
    caller_entry* e = entry_of(family, caller);
    if (e == NULL)
        callers_over++;
    else {
        e->calls++;
        e->last_frame = frames;
    }
    if (!changed || family == PREBURST_GX_CENSUS_COLOR_UPDATE) {
        if (family != PREBURST_GX_CENSUS_COLOR_UPDATE)
            pending &= ~bit; // GX holds what the draws' state holds
        return;
    }
    counts.changes[family]++;
    if (e != NULL)
        e->changes++;
    pending |= bit;
    leaked &= ~bit;
    pending_entry[family] = e != NULL ? (int32_t)(e - callers) : -1;
}

void preburst_gx_census_read(uint32_t mask) {
    uint32_t hit = pending & ~leaked & mask;
    if (hit == 0)
        return;
    leaked |= hit;
    for (uint32_t f = 0; hit != 0; f++, hit >>= 1) {
        if ((hit & 1) == 0)
            continue;
        counts.leaks[f]++;
        if (pending_entry[f] < 0)
            continue;
        caller_entry* e = &callers[pending_entry[f]];
        if (e->leaks++ == 0)
            e->reader = (uintptr_t)__builtin_return_address(0);
    }
}

void preburst_gx_census_viewport(const float viewport[6], const void* caller) {
    value v = {0};
    memcpy(v.f, viewport, 6 * sizeof(float));
    set(PREBURST_GX_CENSUS_VIEWPORT, &v, caller);
}

void preburst_gx_census_scissor(uint32_t left, uint32_t top, uint32_t width, uint32_t height, const void* caller) {
    const value v = {.i = {(int32_t)left, (int32_t)top, (int32_t)width, (int32_t)height}};
    set(PREBURST_GX_CENSUS_SCISSOR, &v, caller);
}

void preburst_gx_census_scissor_offset(int32_t x, int32_t y, const void* caller) {
    const value v = {.i = {x, y}};
    set(PREBURST_GX_CENSUS_OFFSET, &v, caller);
}

void preburst_gx_census_projection(const float matrix[4][4], int32_t orthographic, const void* caller) {
    // The six values GX keeps (GXSetProjection) and the type.
    const int c = orthographic ? 3 : 2;
    const value v = {.f = {matrix[0][0], matrix[0][c], matrix[1][1], matrix[1][c], matrix[2][2], matrix[2][3]},
                     .i = {orthographic != 0}};
    set(PREBURST_GX_CENSUS_PROJECTION, &v, caller);
}

void preburst_gx_census_position(const float matrix[3][4], uint32_t id, const void* caller) {
    // A setter of the draws' state loads slot 0 and makes it current, as the console's load_screen_space_matrix did
    // (load_camera_view_matrix loaded slot 0 alone, which its callers drew current).
    const uint32_t slot = caller == NULL ? 0 : id / 3;
    value v = {0};
    memcpy(v.f, matrix, 12 * sizeof(float));
    if (caller == NULL)
        current_slot = 0;
    if (slot < slots_kept) {
        slots[slot] = v;
        slots_loaded |= 1u << slot;
    }
    if (caller == NULL || slot == current_slot)
        set(PREBURST_GX_CENSUS_POSITION, &v, caller);
}

void preburst_gx_census_current(uint32_t id, const void* caller) {
    current_slot = id / 3;
    // A slot past those kept holds no matrix the census knows: one that never equals the draws'.
    value v = {.i = {-1}};
    if (current_slot < slots_kept)
        v = (slots_loaded & 1u << current_slot) != 0 ? slots[current_slot] : held_identity;
    set(PREBURST_GX_CENSUS_POSITION, &v, caller);
}

void preburst_gx_census_depth(int32_t test, int32_t compare, int32_t write, const void* caller) {
    const value v = {.i = {test != 0, compare, write != 0}};
    set(PREBURST_GX_CENSUS_DEPTH, &v, caller);
}

void preburst_gx_census_early_depth(int32_t early, const void* caller) {
    const value v = {.i = {early != 0}};
    set(PREBURST_GX_CENSUS_EARLY_DEPTH, &v, caller);
}

void preburst_gx_census_blend(int32_t mode, int32_t source, int32_t destination, int32_t logic_op, const void* caller) {
    const value v = {.i = {mode, source, destination, logic_op}};
    set(PREBURST_GX_CENSUS_BLEND, &v, caller);
}

void preburst_gx_census_alpha_compare(int32_t compare0, int32_t reference0, int32_t op, int32_t compare1,
                                      int32_t reference1, const void* caller) {
    const value v = {.i = {compare0, reference0 & 0xFF, op, compare1, reference1 & 0xFF}};
    set(PREBURST_GX_CENSUS_ALPHA, &v, caller);
}

void preburst_gx_census_cull(int32_t mode, const void* caller) {
    const value v = {.i = {mode}};
    set(PREBURST_GX_CENSUS_CULL, &v, caller);
}

void preburst_gx_census_color_update(int32_t on, const void* caller) {
    const value v = {.i = {on != 0}};
    set(PREBURST_GX_CENSUS_COLOR_UPDATE, &v, caller);
}

void preburst_gx_census_frame_end(void) { frames++; }

void preburst_gx_census_get_counts(preburst_gx_census_counts* out) { *out = counts; }

const char* preburst_gx_census_family(uint32_t family) { return family < families ? family_names[family] : NULL; }

void preburst_gx_census_print(void) {
    const uintptr_t base = (uintptr_t)&preburst_gx_census_read;
    for (uint32_t i = 0; i < callers_kept; i++) {
        const caller_entry* e = &callers[i];
        if (e->caller == 0)
            continue;
        const int below = e->caller < base;
        printf("preburst_gx_census_caller: %s %c0x%" PRIxPTR " calls %" PRIu64 " changes %" PRIu64 " leaks %" PRIu64
               " frames %" PRIu64 "-%" PRIu64,
               family_names[e->family], below ? '-' : '+', below ? base - e->caller : e->caller - base, e->calls,
               e->changes, e->leaks, e->first_frame, e->last_frame);
        if (e->reader != 0) {
            const int reader_below = e->reader < base;
            printf(" reader %c0x%" PRIxPTR, reader_below ? '-' : '+',
                   reader_below ? base - e->reader : e->reader - base);
        }
        putchar('\n');
    }
    if (callers_over != 0)
        printf("preburst_gx_census_caller: over %" PRIu64 "\n", callers_over);
}
