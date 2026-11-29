// SPDX-License-Identifier: GPL-3.0-or-later
// The roots of the walked files that the game reads as untyped pointers, as types for importer/preburst.schema to name.
// Each has the layout of the pointers the game reads on any host, so the game's code reads the importer's copy as it
// read the console's.
#ifndef PREBURST_IMPORT_WALK_ROOTS_H
#define PREBURST_IMPORT_WALK_ROOTS_H

#include "pso/map/CsnGeometry.h"
#include "pso/render/GinjaModel.h"
#include "pso/system/NinjaTypes.h"
#include "pso/system/scene/TSceneMaterial.h"
#include "pso/ui/window/TWindowKeyBoardSoft.h"

#include <cstddef>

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

// A scene's root, which the game reads as SceneMaterialRoot (pso/system/scene/TSceneMaterial.h) but whose first word
// it reads only as the bytes "fmt1" (strncmp, TScene.cpp:563,801): the bytes are the console's in any order.
struct SceneMaterialFile {
    char format[4];
    u32 flags;
    s16 count, reserved;
    f32 radius;
    SceneMaterialSection* sections;
    NJS_TEXLIST* texlist;
};
static_assert(sizeof(SceneMaterialFile) == sizeof(SceneMaterialRoot) &&
                  alignof(SceneMaterialFile) == alignof(SceneMaterialRoot) &&
                  offsetof(SceneMaterialFile, flags) == offsetof(SceneMaterialRoot, flags) &&
                  offsetof(SceneMaterialFile, count) == offsetof(SceneMaterialRoot, count) &&
                  offsetof(SceneMaterialFile, reserved) == offsetof(SceneMaterialRoot, reserved) &&
                  offsetof(SceneMaterialFile, radius) == offsetof(SceneMaterialRoot, radius) &&
                  offsetof(SceneMaterialFile, sections) == offsetof(SceneMaterialRoot, sections) &&
                  offsetof(SceneMaterialFile, texlist) == offsetof(SceneMaterialRoot, texlist),
              "the game reads a scene's root as SceneMaterialRoot");

// An animated object's motion, NJS_MOTION with its rows named by their channels, two or three, as
// set_motion_row_stride steps them (MotionContext.cpp:115-150).
struct SceneMotion {
    union {
        NJS_MDATA2* rows2;
        NJS_MDATA3* rows3;
    } mdata;
    u32 nbFrame;
    u16 type;
    u16 inp_fn;
};
static_assert(sizeof(SceneMotion) == sizeof(NJS_MOTION) && alignof(SceneMotion) == alignof(NJS_MOTION) &&
                  offsetof(SceneMotion, mdata) == offsetof(NJS_MOTION, mdata) &&
                  offsetof(SceneMotion, nbFrame) == offsetof(NJS_MOTION, nbFrame) &&
                  offsetof(SceneMotion, type) == offsetof(NJS_MOTION, type) &&
                  offsetof(SceneMotion, inp_fn) == offsetof(NJS_MOTION, inp_fn),
              "the game reads an animated object's motion as NJS_MOTION");

// A node's row of a motion of the players' or the NPCs', which the game samples with packed rotation
// (set_motion_packed_rotation, TObjMotion.cpp:261-262, TObjNpcBase.cpp:417, TObjPlayer.cpp:1351): its position keys
// are NJS_MKEY_F and its angle keys NJS_MKEY_SA, three 16-bit angles at a 16-bit frame (sample_motion_angle_keys_s16,
// MotionSampling.cpp, picked by MotionContext.cpp:151-152,399-400). The game reads it as NJS_MDATA2.
struct PackedMotionRow {
    void* positions; // NJS_MKEY_F
    void* angles;    // NJS_MKEY_SA
    u32 nb[2];       // their counts
};
static_assert(sizeof(PackedMotionRow) == sizeof(NJS_MDATA2) && alignof(PackedMotionRow) == alignof(NJS_MDATA2) &&
                  offsetof(PackedMotionRow, positions) == offsetof(NJS_MDATA2, p[0]) &&
                  offsetof(PackedMotionRow, angles) == offsetof(NJS_MDATA2, p[1]) &&
                  offsetof(PackedMotionRow, nb) == offsetof(NJS_MDATA2, nb),
              "the game reads a packed motion's row as NJS_MDATA2");

// A motion of the players' or the NPCs': NJS_MOTION of type 3 with packed rows.
struct PackedMotion {
    PackedMotionRow* mdata;
    u32 nbFrame;
    u16 type;
    u16 inp_fn;
};
static_assert(sizeof(PackedMotion) == sizeof(NJS_MOTION) && alignof(PackedMotion) == alignof(NJS_MOTION) &&
                  offsetof(PackedMotion, mdata) == offsetof(NJS_MOTION, mdata) &&
                  offsetof(PackedMotion, nbFrame) == offsetof(NJS_MOTION, nbFrame) &&
                  offsetof(PackedMotion, type) == offsetof(NJS_MOTION, type) &&
                  offsetof(PackedMotion, inp_fn) == offsetof(NJS_MOTION, inp_fn),
              "the game reads a packed motion as NJS_MOTION");

// 32 bytes of a Ginja display list, which GXCallDisplayList reads from a 32-byte boundary (GinjaMaterial.cpp:478):
// GinjaDrawRecord::display_list points to a run of them.
struct alignas(32) GinjaDisplayBlock {
    u8 bytes[0x20];
};

// A floor's collision root, the pointer to its groups that load_scene_data hands set_groups (TScene.cpp:521).
struct CsnCollisionRoot {
    CsnGroup* groups;
};
static_assert(sizeof(CsnCollisionRoot) == sizeof(CsnGroup*), "the game reads a collision root as CsnGroup**");

#endif
