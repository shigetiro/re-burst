// SPDX-License-Identifier: GPL-3.0-or-later
// The roots of the walked files that the game reads as untyped pointers, as types for importer/preburst.schema to name.
// Each has the layout of the pointers the game reads on any host, so the game's code reads the importer's copy as it
// read the console's.
#ifndef PREBURST_IMPORT_WALK_ROOTS_H
#define PREBURST_IMPORT_WALK_ROOTS_H

#include "pso/system/NinjaTypes.h"
#include "pso/ui/window/TWindowKeyBoardSoft.h"

// A text pair's root, which load_text_resource_pair returns as void** and TLanguage reads as text_resource[0] and
// text_resource[1] (TLanguage.cpp:138-139).
struct TextResourceRoot {
    SoftKeyboardLayout* keyboard; // soft_keyboard_layouts
    char*** groups;               // text_language_group_table
};
static_assert(sizeof(TextResourceRoot) == 2 * sizeof(void*) && alignof(TextResourceRoot) == alignof(void*),
              "the game reads a text pair's root as two void pointers");

// A motion's row for a node with three channels, a position, an angle or a quaternion and a scale, as the game reads
// it through set_motion_row_stride (MotionContext.cpp:115-134): the decompilation names only NJS_MDATA2.
struct NJS_MDATA3 {
    void* p[3]; // the channels' keys
    u32 nb[3];  // their counts
};
static_assert(sizeof(NJS_MDATA2) ==
                  (2 * sizeof(void*) + 2 * sizeof(u32) + alignof(void*) - 1) / alignof(void*) * alignof(void*),
              "set_motion_row_stride steps a row of two channels as two pointers and two counts");
static_assert(sizeof(NJS_MDATA3) ==
                  (3 * sizeof(void*) + 3 * sizeof(u32) + alignof(void*) - 1) / alignof(void*) * alignof(void*),
              "set_motion_row_stride steps a row of three channels as three pointers and three counts");

#endif
