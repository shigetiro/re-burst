// sonar-shadow: portability
// pso-decomp's pso/ui/window/WindowLayoutRecord.h, with one change: the three records that hold a pointer (the text
// record, kind 3, and the sprite records, kinds 6 and 7) are packed to 4 bytes. A window's layout is a structure of
// records one after another, which init_window_layout_entries walks by each record's size from its kind. On the host a
// pointer's alignment of 8 put 4 bytes of padding before such a record whenever the one before it ended at 4 past 8,
// and the walk read the padding as a record of kind 0 and the rest out of step: the field's status window
// (status_window_layout_entries, TWindowStatus.cpp:30-47) made 6 of its 15 entries and update_hp_tp_values crashed on
// entry 9 (measured). Packed, the records follow one another as on the console, and a record's size is the console's
// with its pointer 8 bytes wide. Retired by the decompilation's layouts and walk not relying on the console's spacing
// of records (a table of record pointers, or records of one size), if the data and the walk still match.
#ifndef PSO_UNK_WINDOWLAYOUTRECORD_H
#define PSO_UNK_WINDOWLAYOUTRECORD_H

#include "types.h"

struct NJS_TEXLIST;
#include <stddef.h>

// Records of a window layout table (cols, rows, then cols * rows records), read by
// init_window_layout_entries: the first word is the record type, which selects the entry
// class and the record size. Each record follows the one before it with no gap, at 4-byte steps.
#pragma pack(push, 4)

// Packed layout descriptor for a gauge entry.
struct StatusGaugeLayout {
    u32 kind;
    f32 pos[2];
    f32 depth;
    u32 color;
    u32 flags;
    f32 length;
    f32 maximum;
    f32 target;
};

LAYOUT_ASSERT(StatusGaugeLayout_size, sizeof(StatusGaugeLayout) == 0x24);

// Type 2 (0x2C bytes), read by TWindowStatusGaugeFeedback::init_layout_entry_copy.
struct LayoutEntryCopyRecord {
    StatusGaugeLayout gauge;
    u32 color_rising;
    u32 color_falling;
};

LAYOUT_ASSERT(LayoutEntryCopyRecord_size, sizeof(LayoutEntryCopyRecord) == 0x2C);

// Type 3 (0x1C bytes), read by construct_text_entry.
#pragma pack(push, 4)
struct TextLayoutRecord {
    s32 type;
    f32 pos[2];
    f32 depth;
    u32 color;
    s32 flags;
    const char *text;
};
#pragma pack(pop)

// Types 4 and 5 (0x1C bytes), read by the TWindowLayoutNumber and TWindowLayoutCountingNumber
// constructors.
struct ValueLayoutRecord {
    s32 type;
    f32 pos[2];
    f32 depth;
    u32 color;
    s32 flags;
    s32 value;
};

// Type 6 (0x30 bytes), read by WindowSpritePart::init_part_scaled: u and v are texel
// coordinates (divided by 256).
#pragma pack(push, 4)
struct SpritePartLayoutRecord {
    s32 type;
    f32 pos[2];
    f32 size[2];
    f32 u;
    f32 v;
    f32 depth;
    s32 color;
    NJS_TEXLIST **texture_list_slot;
    s32 texture;
    s32 flags;
};

// Type 7 (0x38 bytes), with normalized texture coordinates.
struct DirectSpritePartLayoutRecord {
    s32 type;
    f32 pos[2];
    f32 size[2];
    f32 u0;
    f32 v0;
    f32 u1;
    f32 v1;
    f32 depth;
    s32 color;
    NJS_TEXLIST **texture_list_slot;
    s32 texture;
    s32 flags;
};
#pragma pack(pop)

LAYOUT_ASSERT(SpritePartLayoutRecordSize, sizeof(SpritePartLayoutRecord) == 0x30);
LAYOUT_ASSERT(DirectSpritePartLayoutRecordSize, sizeof(DirectSpritePartLayoutRecord) == 0x38);

// Types 8, 9 and 12 (4 bytes): the entry reads nothing but the type.
struct TypeLayoutRecord {
    s32 type;
};

// Types 10 and 11 (0xC bytes), read by the HelpItemRarityStarRow and HelpItemStatCompareRow
// constructors.
struct PointLayoutRecord {
    s32 type;
    f32 pos[2];
};
#pragma pack(pop)

// Window descriptor passed to the TWindowBase constructor and read by
// TWindowBase::init_window: layout goes to init_window_layout_entries, flags bits 1/2/0x20
// select rendering and the open sound.
struct WindowDescriptor {
    f32 size[2];
    f32 sort_depth;
    const void *layout;
    u32 flags;
};

LAYOUT_ASSERT(WindowDescriptorSize, sizeof(WindowDescriptor) == 0x14);
LAYOUT_ASSERT(WindowDescriptorLayoutOffset, offsetof(WindowDescriptor, layout) == 0xC);
LAYOUT_ASSERT(WindowDescriptorFlagsOffset, offsetof(WindowDescriptor, flags) == 0x10);

#endif
