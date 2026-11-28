// SPDX-License-Identifier: GPL-3.0-or-later
// The roots of the walked files that the game reads as untyped pointers, as types for importer/osp.schema to name.
// Each has the layout of the pointers the game reads on any host, so the game's code reads the importer's copy as it
// read the console's.
#ifndef OSP_IMPORT_WALK_ROOTS_H
#define OSP_IMPORT_WALK_ROOTS_H

#include "pso/ui/window/TWindowKeyBoardSoft.h"

// A text pair's root, which load_text_resource_pair returns as void** and TLanguage reads as text_resource[0] and
// text_resource[1] (TLanguage.cpp:138-139).
struct TextResourceRoot {
    SoftKeyboardLayout* keyboard; // soft_keyboard_layouts
    char*** groups;               // text_language_group_table
};
static_assert(sizeof(TextResourceRoot) == 2 * sizeof(void*) && alignof(TextResourceRoot) == alignof(void*),
              "the game reads a text pair's root as two void pointers");

#endif
