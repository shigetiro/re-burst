// sonar-override: psov3 .text:0x80257D44 portability
// A window's layout is a row of records of several kinds, and the walk steps past each by its size. It steps past a
// text record (kind 3, TextLayoutRecord) by 0x1C bytes, the console's size; on the host the record's text pointer is
// 8 bytes, and the record 0x20 bytes. So in a row with a record after a text one, the walk read the next record 4
// bytes early: in the field's status window (status_window_layout_entries, TWindowStatus.cpp:30-47, 15 records) it
// read the high word of the first text record's NULL pointer as a record of kind 0, then a color as a kind no case
// takes, and made 3 of the 15 entries, so update_hp_tp_values crashed on entry 9 when Pioneer 2's field opened
// (measured: sizeof(TextLayoutRecord) 32, then 3 entries made). Here the walk steps past a text record by its size.
// The other strides are the host's sizes already: kinds 1, 2, 6 and 7 by sizeof, and kinds 0, 4, 5, 10 and 11 hold
// no pointer and are their console sizes on the host too; the shadowed WindowLayoutRecord.h packs the records with
// a pointer, so that none has padding before it. Retired by the decompilation stepping past a text record by
// sizeof(TextLayoutRecord), if the function still matches.
void init_window_layout_entries(WindowLayoutEntries *entries, const void *layout, s32 client) {
    const WindowLayoutEntriesDesc *desc = static_cast<const WindowLayoutEntriesDesc *>(layout);
    u32 cols;
    u32 rows;
    u32 *rec;
    void **out;
    WindowSpritePart *o;
    if (desc == NULL) {
        entries->count = 0;
        entries->items = NULL;
        return;
    }
    rows = desc->rows;
    entries->count = desc->cols * rows;
    if (entries->count == 0) {
        entries->count = 0;
        entries->items = NULL;
        return;
    }
    entries->items = new void *[entries->count];
    out = entries->items;
    while (rows-- != 0) {
        cols = desc->cols;
        rec = const_cast<u32 *>(desc->recs);
        while (cols-- != 0) {
            // CodeWarrior: the entry classes are abstract there (their vtables keep calc_bar_width 0),
            // so each one is allocated and constructed by hand.
            switch (*rec) {
            case 0:
#ifdef __MWERKS__
                o = (WindowSpritePart *)(::operator new(0x18));
                if (o != NULL) {
                    o = (WindowSpritePart *)__ct__17TWindowLayoutRectFPUcl(o, (u8 *)rec, client);
                }
#else
                o = (WindowSpritePart *)(new TWindowLayoutRect((u8 *)rec, client));
#endif
                *out = o;
                rec += 0x14 / 4;
                break;
            case 1:
                o = (WindowSpritePart *)(new TWindowStatusGauge(reinterpret_cast<StatusGaugeLayout *>(rec), client));
                *out = o;
                rec += sizeof(StatusGaugeLayout) / 4;
                break;
            case 2:
                o = (WindowSpritePart *)(new TWindowStatusGaugeFeedback(reinterpret_cast<LayoutEntryCopyRecord *>(rec), client));
                *out = o;
                rec += sizeof(LayoutEntryCopyRecord) / 4;
                break;
            case 3:
#ifdef __MWERKS__
                o = (WindowSpritePart *)(::operator new(0x2C));
                if (o != NULL) {
                    o = (WindowSpritePart *)__ct__15WindowTextEntryFP16TextLayoutRecordl(o, reinterpret_cast<TextLayoutRecord *>(rec), client);
                }
#else
                o = (WindowSpritePart *)(new WindowTextEntry(reinterpret_cast<TextLayoutRecord *>(rec), client));
#endif
                *out = o;
                rec += sizeof(TextLayoutRecord) / 4;
                break;
            case 4:
#ifdef __MWERKS__
                o = (WindowSpritePart *)(::operator new(0x24));
                if (o != NULL) {
                    o = (WindowSpritePart *)__ct__19TWindowLayoutNumberFP17ValueLayoutRecordl(o, reinterpret_cast<ValueLayoutRecord *>(rec), client);
                }
#else
                o = (WindowSpritePart *)(new TWindowLayoutNumber(reinterpret_cast<ValueLayoutRecord *>(rec), client));
#endif
                *out = o;
                rec += 0x1C / 4;
                break;
            case 5:
#ifdef __MWERKS__
                o = (WindowSpritePart *)(::operator new(0x30));
                if (o != NULL) {
                    o = (WindowSpritePart *)__ct__27TWindowLayoutCountingNumberFP17ValueLayoutRecordl(o, reinterpret_cast<ValueLayoutRecord *>(rec), client);
                }
#else
                o = (WindowSpritePart *)(new TWindowLayoutCountingNumber(reinterpret_cast<ValueLayoutRecord *>(rec), client));
#endif
                *out = o;
                rec += 0x1C / 4;
                break;
            case 6:
#ifdef __MWERKS__
                o = (WindowSpritePart *)(::operator new(sizeof(WindowSpritePart)));
                if (o != NULL) {
                    o = (WindowSpritePart *)__ct__16WindowSpritePartFP22SpritePartLayoutRecordl(o, reinterpret_cast<SpritePartLayoutRecord *>(rec), client);
                }
#else
                o = (WindowSpritePart *)(new WindowSpritePart(reinterpret_cast<SpritePartLayoutRecord *>(rec), client));
#endif
                *out = o;
                rec += sizeof(SpritePartLayoutRecord) / 4;
                break;
            case 7:
#ifdef __MWERKS__
                o = (WindowSpritePart *)(::operator new(sizeof(WindowSpritePart)));
                if (o != NULL) {
                    o = (WindowSpritePart *)__ct__16WindowSpritePartFP28DirectSpritePartLayoutRecordl(o, reinterpret_cast<DirectSpritePartLayoutRecord *>(rec), client);
                }
#else
                o = (WindowSpritePart *)(new WindowSpritePart(reinterpret_cast<DirectSpritePartLayoutRecord *>(rec), client));
#endif
                *out = o;
                rec += sizeof(DirectSpritePartLayoutRecord) / 4;
                break;
            case 8:
#ifdef __MWERKS__
                o = (WindowSpritePart *)(::operator new(0x38));
                if (o != NULL) {
                    o = (WindowSpritePart *)__ct__11ItemListRowFPUcl(o, (u8 *)rec, client);
                }
#else
                o = (WindowSpritePart *)(new ItemListRow((u8 *)rec, client));
#endif
                *out = o;
                rec += 1;
                break;
            case 9:
#ifdef __MWERKS__
                o = (WindowSpritePart *)(::operator new(0x28));
                if (o != NULL) {
                    o = (WindowSpritePart *)__ct__13LabelValueRowFPUcl(o, (u8 *)rec, client);
                }
#else
                o = (WindowSpritePart *)(new LabelValueRow((u8 *)rec, client));
#endif
                *out = o;
                rec += 1;
                break;
            case 10:
#ifdef __MWERKS__
                o = (WindowSpritePart *)(::operator new(0x14));
                if (o != NULL) {
                    o = (WindowSpritePart *)__ct__21HelpItemRarityStarRowFP17PointLayoutRecordl(o, reinterpret_cast<PointLayoutRecord *>(rec), client);
                }
#else
                o = (WindowSpritePart *)(new HelpItemRarityStarRow(reinterpret_cast<PointLayoutRecord *>(rec), client));
#endif
                *out = o;
                rec += 0xC / 4;
                break;
            case 11:
#ifdef __MWERKS__
                o = (WindowSpritePart *)(::operator new(0x24));
                if (o != NULL) {
                    o = (WindowSpritePart *)__ct__22HelpItemStatCompareRowFP17PointLayoutRecordl(o, reinterpret_cast<PointLayoutRecord *>(rec), client);
                }
#else
                o = (WindowSpritePart *)(new HelpItemStatCompareRow(reinterpret_cast<PointLayoutRecord *>(rec), client));
#endif
                *out = o;
                rec += 0xC / 4;
                break;
            case 12:
#ifdef __MWERKS__
                o = (WindowSpritePart *)(::operator new(0x28));
                if (o != NULL) {
                    o = (WindowSpritePart *)__ct__12TGameListRowFPUcl(o, (u8 *)rec, client);
                }
#else
                o = (WindowSpritePart *)(new TGameListRow((u8 *)rec, client));
#endif
                *out = o;
                rec += 1;
                break;
            }
            out++;
        }
    }
}
