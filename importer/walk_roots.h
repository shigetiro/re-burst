// SPDX-License-Identifier: GPL-3.0-or-later
// The roots of the walked files that the game reads as untyped pointers, as types for importer/preburst.schema to name.
// Each has the layout of the pointers the game reads on any host, so the game's code reads the importer's copy as it
// read the console's.
#ifndef PREBURST_IMPORT_WALK_ROOTS_H
#define PREBURST_IMPORT_WALK_ROOTS_H

#include "pso/camera/TCameraScripted.h"
#include "pso/item/TItemData.h"
#include "pso/item/armor/TItemProArmor.h"
#include "pso/item/item_pmt.h"
#include "pso/item/mag/TItemMag.h"
#include "pso/item/shop/ShopArmorStock.h"
#include "pso/item/shop/ShopToolStock.h"
#include "pso/item/shop/ShopWeaponStock.h"
#include "pso/map/CsnGeometry.h"
#include "pso/render/GinjaModel.h"
#include "pso/system/NinjaTypes.h"
#include "pso/system/scene/TScene.h"
#include "pso/system/scene/TSceneMaterial.h"
#include "pso/ui/city/JudgeItem.h"
#include "pso/ui/hud/RadarMapData.h"
#include "pso/ui/window/TWindowDD.h"
#include "pso/ui/window/TWindowKeyBoardSoft.h"
#include "pso/weapon/TItemWeapon.h"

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
// it reads only as the bytes "fmt1" or "fmt2" (strncmp, TScene.cpp:563,801): the bytes are the console's in any order.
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

// An object of a scene's section that does not move, as the game reads it, SceneMaterialStatic, its first word named
// by its flags: the object's node, or its indirect record when they hold 0x200 (resolve_indirect_node_record,
// TScene.cpp:122-134). The decompilation's union has no name, which importer/preburst.schema's union needs.
struct SceneObject {
    union {
        NJS_OBJECT* node;
        SceneIndirectRecord* indirect;
    } target;
    SceneMaterialUv* uv;
    SceneMaterialCycle* cycle;
    u32 flags;
};
static_assert(sizeof(SceneObject) == sizeof(SceneMaterialStatic) &&
                  alignof(SceneObject) == alignof(SceneMaterialStatic) &&
                  offsetof(SceneObject, target) == offsetof(SceneMaterialStatic, node) &&
                  offsetof(SceneObject, target) == offsetof(SceneMaterialStatic, indirect) &&
                  offsetof(SceneObject, uv) == offsetof(SceneMaterialStatic, uv) &&
                  offsetof(SceneObject, cycle) == offsetof(SceneMaterialStatic, cycle) &&
                  offsetof(SceneObject, flags) == offsetof(SceneMaterialStatic, flags),
              "the game reads a section's object as SceneMaterialStatic");

// An object of a scene's section that moves by its motion, as the game reads it, SceneMaterialAnimated, its first word
// named as SceneObject's.
struct SceneAnimatedObject {
    union {
        NJS_OBJECT* node;
        SceneIndirectRecord* indirect;
    } target;
    NJS_MOTION* motion;
    u32 unknown;
    f32 frame, speed;
    SceneMaterialUv* uv;
    SceneMaterialCycle* cycle;
    u32 flags;
};
static_assert(sizeof(SceneAnimatedObject) == sizeof(SceneMaterialAnimated) &&
                  alignof(SceneAnimatedObject) == alignof(SceneMaterialAnimated) &&
                  offsetof(SceneAnimatedObject, target) == offsetof(SceneMaterialAnimated, node) &&
                  offsetof(SceneAnimatedObject, target) == offsetof(SceneMaterialAnimated, indirect) &&
                  offsetof(SceneAnimatedObject, motion) == offsetof(SceneMaterialAnimated, motion) &&
                  offsetof(SceneAnimatedObject, unknown) == offsetof(SceneMaterialAnimated, unknown) &&
                  offsetof(SceneAnimatedObject, frame) == offsetof(SceneMaterialAnimated, frame) &&
                  offsetof(SceneAnimatedObject, speed) == offsetof(SceneMaterialAnimated, speed) &&
                  offsetof(SceneAnimatedObject, uv) == offsetof(SceneMaterialAnimated, uv) &&
                  offsetof(SceneAnimatedObject, cycle) == offsetof(SceneMaterialAnimated, cycle) &&
                  offsetof(SceneAnimatedObject, flags) == offsetof(SceneMaterialAnimated, flags),
              "the game reads a section's moving object as SceneMaterialAnimated");

// An animated object's motion, NJS_MOTION with its rows named by their channels, two or three, as
// set_motion_row_stride steps them (MotionContext.cpp:115-150), and the rows of a position and a quaternion, type
// 0x2001, which are NJS_MDATA2 too.
struct SceneMotion {
    union {
        NJS_MDATA2* rows2;
        NJS_MDATA3* rows3;
        NJS_MDATA2* rows2q;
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

// A packed motion's row of three channels, a position, an angle and a scale: the photon blasts' type 7 motions
// (bml-packed.ninja). The game reads it as NJS_MDATA3.
struct PackedMotionRow3 {
    void* positions; // NJS_MKEY_F
    void* angles;    // NJS_MKEY_SA
    void* scales;    // NJS_MKEY_F
    u32 nb[3];       // their counts
};
static_assert(sizeof(PackedMotionRow3) == sizeof(NJS_MDATA3) && alignof(PackedMotionRow3) == alignof(NJS_MDATA3) &&
                  offsetof(PackedMotionRow3, positions) == offsetof(NJS_MDATA3, p[0]) &&
                  offsetof(PackedMotionRow3, angles) == offsetof(NJS_MDATA3, p[1]) &&
                  offsetof(PackedMotionRow3, scales) == offsetof(NJS_MDATA3, p[2]) &&
                  offsetof(PackedMotionRow3, nb) == offsetof(NJS_MDATA3, nb),
              "the game reads a packed motion's row of three channels as NJS_MDATA3");

// A packed motion of type 7.
struct PackedMotion3 {
    PackedMotionRow3* mdata;
    u32 nbFrame;
    u16 type;
    u16 inp_fn;
};
static_assert(sizeof(PackedMotion3) == sizeof(NJS_MOTION) && alignof(PackedMotion3) == alignof(NJS_MOTION) &&
                  offsetof(PackedMotion3, mdata) == offsetof(NJS_MOTION, mdata) &&
                  offsetof(PackedMotion3, nbFrame) == offsetof(NJS_MOTION, nbFrame) &&
                  offsetof(PackedMotion3, type) == offsetof(NJS_MOTION, type) &&
                  offsetof(PackedMotion3, inp_fn) == offsetof(NJS_MOTION, inp_fn),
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

// A weapon's record of ItemPMT.prs, which the game reads as WeaponParams (pso/item/item_pmt.h), its first 8 bytes as
// ItemPmtHeader (lookup_item_pmt_record, TItemData.cpp) and its byte at 0x1A as the index of its stat boost
// (get_item_stat_boost_record, item_pmt.cpp).
struct ItemPmtWeaponRecord {
    ItemPmtHeader header;
    u16 class_flags, atp_min, atp_max, atp_required, mst_required, ata_required, mst;
    u8 max_grind, photon_color, special, ata;
    u8 stat_boost;
    u8 gun_point_joint;
    u8 trail_joints[4];
    u8 color_node;
    u8 effect_nodes[3];
    u8 pad_24[2];
    u8 technique_boost, flags;
};
static_assert(sizeof(ItemPmtWeaponRecord) == 0x28 && sizeof(WeaponParams) == sizeof(ItemPmtWeaponRecord) &&
                  offsetof(ItemPmtWeaponRecord, class_flags) == offsetof(WeaponParams, class_flags) &&
                  offsetof(ItemPmtWeaponRecord, mst) == offsetof(WeaponParams, mst) &&
                  offsetof(ItemPmtWeaponRecord, max_grind) == offsetof(WeaponParams, max_grind) &&
                  offsetof(ItemPmtWeaponRecord, ata) == offsetof(WeaponParams, ata) &&
                  offsetof(ItemPmtWeaponRecord, stat_boost) == offsetof(WeaponParams, stat_boost) &&
                  offsetof(ItemPmtWeaponRecord, gun_point_joint) == offsetof(WeaponParams, gun_point_joint) &&
                  offsetof(ItemPmtWeaponRecord, effect_nodes) == offsetof(WeaponParams, effect_nodes) &&
                  offsetof(ItemPmtWeaponRecord, technique_boost) == offsetof(WeaponParams, technique_boost) &&
                  offsetof(ItemPmtWeaponRecord, flags) == offsetof(WeaponParams, flags),
              "the game reads a weapon's record as WeaponParams, 0x28 bytes a record");

// An armor's or a shield's record, which the game reads as ArmorPmtEntry (pso/item/item_pmt.h), its first 8 bytes as
// ItemPmtHeader and its byte at 0x18 as the index of its stat boost (get_item_stat_boost_record, item_pmt.cpp).
struct ItemPmtArmorRecord {
    ItemPmtHeader header;
    s16 dfp, evp;
    u8 block_particle;
    s8 block_effect;
    u16 class_flags;
    u8 required_level;
    s8 efr, eth, eic, edk, elt;
    u8 dfp_range, evp_range;
    u8 stat_boost;
    u8 pad_19;
    u8 model_type;
};
static_assert(sizeof(ItemPmtArmorRecord) == 0x1C && sizeof(ArmorPmtEntry) == sizeof(ItemPmtArmorRecord) &&
                  offsetof(ItemPmtArmorRecord, dfp) == offsetof(ArmorPmtEntry, dfp) &&
                  offsetof(ItemPmtArmorRecord, class_flags) == offsetof(ArmorPmtEntry, class_flags) &&
                  offsetof(ItemPmtArmorRecord, elt) == offsetof(ArmorPmtEntry, elt) &&
                  offsetof(ItemPmtArmorRecord, evp_range) == offsetof(ArmorPmtEntry, evp_range) &&
                  offsetof(ItemPmtArmorRecord, stat_boost) == offsetof(ArmorPmtEntry, stat_boost) &&
                  offsetof(ItemPmtArmorRecord, model_type) == offsetof(ArmorPmtEntry, model_type),
              "the game reads an armor's record as ArmorPmtEntry, 0x1C bytes a record");

// A mag's record, which the game reads as MagPmtRecord (pso/item/item_pmt.h), its first 8 bytes as ItemPmtHeader. The
// console steps the records 0x18 bytes apart (get_pmt_record), the 2 after class_flags padding.
struct ItemPmtMagRecord {
    ItemPmtHeader header;
    s16 feed_table;
    u8 photon_blast, activation_rate;
    u8 trigger_actions[4], trigger_modes[4];
    u16 class_flags;
};
static_assert(sizeof(ItemPmtMagRecord) == 0x18 &&
                  offsetof(ItemPmtMagRecord, feed_table) == offsetof(MagPmtRecord, feed_table) &&
                  offsetof(ItemPmtMagRecord, activation_rate) == offsetof(MagPmtRecord, activation_rate) &&
                  offsetof(ItemPmtMagRecord, trigger_modes) == offsetof(MagPmtRecord, trigger_modes) &&
                  offsetof(ItemPmtMagRecord, class_flags) == offsetof(MagPmtRecord, class_flags),
              "the game reads a mag's record as MagPmtRecord, 0x18 bytes a record");

// The Japanese word select data, ws_data_jp.bin's root, which ws_data_load reads as WordSelectDataUS but only its first
// four tables of (TWindowDD_WordSelect.cpp:1506-1511): the file holds no more.
struct WordSelectDataJP {
    char** word_strings;
    TWindowDDValueList* base;
    TWindowDDValueList* table;
    s16* word_string_index;
};
static_assert(offsetof(WordSelectDataJP, base) == offsetof(WordSelectDataUS, base) &&
                  offsetof(WordSelectDataJP, table) == offsetof(WordSelectDataUS, table) &&
                  offsetof(WordSelectDataJP, word_string_index) == offsetof(WordSelectDataUS, word_string_index) &&
                  sizeof(WordSelectDataJP) == offsetof(WordSelectDataUS, word_variant_lists),
              "the game reads the Japanese root as WordSelectDataUS's first four tables");

// The German and French word select data's root is the decompilation's WordSelectDataDEFR, which ws_data_load reads
// (TWindowDD_WordSelect.cpp:1543-1565): the French file's ends with the seventh table.

// The Spanish word select data's root: WordSelectDataEU whole, which ws_data_load reads
// (TWindowDD_WordSelect.cpp:1529-1538), and the word the file holds after it, which no code reads. WordSelectDataEU
// adds its two fields to WordSelectDataDEFR's tables, so its fields' places are stated by the sizes.
struct WordSelectDataES {
    char** word_strings;
    TWindowDDValueList* base;
    TWindowDDValueList* table;
    s16* word_string_index;
    TWindowDDValueList* word_variant_lists;
    TWindowDDValueList* word_form_lists;
    u8* word_form_index;
    u8 pad_1C[4];
    u8* spanish_prefix_categories;
    u8 tail[4];
};
static_assert(offsetof(WordSelectDataES, base) == offsetof(WordSelectDataDEFR, base) &&
                  offsetof(WordSelectDataES, table) == offsetof(WordSelectDataDEFR, table) &&
                  offsetof(WordSelectDataES, word_string_index) == offsetof(WordSelectDataDEFR, word_string_index) &&
                  offsetof(WordSelectDataES, word_variant_lists) == offsetof(WordSelectDataDEFR, word_variant_lists) &&
                  offsetof(WordSelectDataES, word_form_lists) == offsetof(WordSelectDataDEFR, word_form_lists) &&
                  offsetof(WordSelectDataES, word_form_index) == offsetof(WordSelectDataDEFR, word_form_index) &&
                  offsetof(WordSelectDataES, pad_1C) == sizeof(WordSelectDataDEFR) &&
                  offsetof(WordSelectDataES, spanish_prefix_categories) + sizeof(u8*) == sizeof(WordSelectDataEU) &&
                  offsetof(WordSelectDataES, tail) == sizeof(WordSelectDataEU),
              "the game reads the Spanish root as WordSelectDataEU");

// A camera bank's motion row, its four channels' keys and counts, as sample_camera_motion steps it through
// set_motion_row_stride (MotionSampling.cpp:12-86; MotionContext.cpp:115-134): a position, a target, a roll and an
// angle.
struct CameraMotionRow {
    void* p[4]; // the channels' keys
    u32 nb[4];  // their counts
};
static_assert(sizeof(CameraMotionRow) ==
                  (4 * sizeof(void*) + 4 * sizeof(u32) + alignof(void*) - 1) / alignof(void*) * alignof(void*),
              "set_motion_row_stride steps a row of four channels as four pointers and four counts");

// The camera of a camera bank's NJS_CACTION: an NJS_CAMERA and the zeros after it, never read.
struct CameraBankCamera {
    NJS_CAMERA camera;
    u32 tail[6];
};

// A camera bank's motion, which the directory points to and the game reads as NJS_MOTION, and the NJS_CACTION the
// file holds after it, its camera and a pointer back to the motion, never read.
struct CameraBankMotion;
struct CameraBankAction {
    CameraBankCamera* camera;
    CameraBankMotion* motion;
};
struct CameraBankMotion {
    NJS_MOTION motion;
    CameraBankAction action;
};
static_assert(offsetof(CameraBankMotion, motion) == 0, "the game reads a bank's motion as NJS_MOTION");

// A camera bank's root as the walk lays it out: CameraMotionDirectory (pso/camera/TCameraScripted.h) and the number
// of its motions after it, which no code reads.
struct CameraBankDirectory {
    CameraBankMotion** motions;
    u16 count;
    u8 pad_06[2];
};
static_assert(offsetof(CameraBankDirectory, motions) == offsetof(CameraMotionDirectory, motions) &&
                  sizeof(CameraBankDirectory::motions) == sizeof(CameraMotionDirectory::motions),
              "the game reads a bank's root as CameraMotionDirectory");

// A texture wave table's root, the pointer to its records, TextureWaveEntry (pso/system/scene/TScene.h), that
// create_texture_wave_tasks reads (TScene.cpp:1050).
struct TextureWaveTable {
    TextureWaveEntry* entries;
};
static_assert(sizeof(TextureWaveTable) == sizeof(TextureWaveEntry*), "the game reads the root as TextureWaveEntry**");

// JudgeItem.rel's root as the walk lays it out: ItemAppraisalRules (pso/ui/city/JudgeItem.h), which load_judge_item
// takes the file's root for (JudgeItem.cpp:183), and a third score list after it, which no code reads.
struct JudgeItemFile {
    AppraisalRollTable* special_rolls;
    AppraisalRollTable* grind_rolls;
    AppraisalRollTable* percentage_rolls;
    AppraisalScoreEntry* special_and_percentage_scores;
    AppraisalScoreEntry* grind_scores;
    AppraisalScoreEntry* unread_scores;
};
static_assert(offsetof(JudgeItemFile, special_rolls) == offsetof(ItemAppraisalRules, special_rolls) &&
                  offsetof(JudgeItemFile, grind_rolls) == offsetof(ItemAppraisalRules, grind_rolls) &&
                  offsetof(JudgeItemFile, percentage_rolls) == offsetof(ItemAppraisalRules, percentage_rolls) &&
                  offsetof(JudgeItemFile, special_and_percentage_scores) ==
                      offsetof(ItemAppraisalRules, special_and_percentage_scores) &&
                  offsetof(JudgeItemFile, grind_scores) == offsetof(ItemAppraisalRules, grind_scores) &&
                  offsetof(JudgeItemFile, unread_scores) == sizeof(ItemAppraisalRules),
              "the game reads JudgeItem.rel's root as ItemAppraisalRules");

// A TextShop*.rel's root, the pointer to its groups, which create_named_lobby_object takes the file's root for as
// const char **** and the counters read as (*shop_text_groups)[group][index] (CounterTextLookup.cpp:16-62).
struct TextShopFile {
    char*** groups;
};
static_assert(sizeof(TextShopFile) == sizeof(const char***), "the game reads the root as const char ****");

#endif
