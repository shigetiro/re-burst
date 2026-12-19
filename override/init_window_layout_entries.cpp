// sonar-override: psov3 .text:0x80257D44 portability
// Walk every window layout record by sizeof(Record) / 4 rather than hardcoded 32-bit byte counts (20, 28, 4, 12) so
// records aligned to alignof(void *) in include/pso/ui/window/WindowLayoutRecord.h, TWindowItemCursor.h and
// TWindowSoundBalance.h step cleanly on both 32-bit and 64-bit hosts.
void init_window_layout_entries(WindowLayoutEntries *entries, const void *layout, s32 client) {
    const WindowLayoutEntriesDesc *desc = static_cast<const WindowLayoutEntriesDesc *>(layout);
    u32 cols;
    u32 rows;
    u32 *rec;
    void **out;
    TWindowItemTexture *o;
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
            switch (*rec) {
            case LAYOUT_RECORD_RECT:
                o = (TWindowItemTexture *)(new TWindowItemCursor(reinterpret_cast<WindowLayoutRectRecord *>(rec),
                                                                 client));
                *out = o;
                rec += sizeof(WindowLayoutRectRecord) / 4;
                break;
            case LAYOUT_RECORD_STATUS_GAUGE:
                o = (TWindowItemTexture *)(new TWindowItemBar(reinterpret_cast<StatusGaugeLayout *>(rec), client));
                *out = o;
                rec += sizeof(StatusGaugeLayout) / 4;
                break;
            case LAYOUT_RECORD_STATUS_GAUGE_FEEDBACK:
                o = (TWindowItemTexture *)(new TWindowItemBarDouble(reinterpret_cast<LayoutEntryCopyRecord *>(rec),
                                                                    client));
                *out = o;
                rec += sizeof(LayoutEntryCopyRecord) / 4;
                break;
            case LAYOUT_RECORD_TEXT:
                o = (TWindowItemTexture *)(new TWindowItemString(reinterpret_cast<TextLayoutRecord *>(rec), client));
                *out = o;
                rec += sizeof(TextLayoutRecord) / 4;
                break;
            case LAYOUT_RECORD_NUMBER:
                o = (TWindowItemTexture *)(new TWindowItemNumber(reinterpret_cast<ValueLayoutRecord *>(rec), client));
                *out = o;
                rec += sizeof(ValueLayoutRecord) / 4;
                break;
            case LAYOUT_RECORD_COUNTING_NUMBER:
                o = (TWindowItemTexture *)(new TWindowItemNumberAdjust(reinterpret_cast<ValueLayoutRecord *>(rec),
                                                                       client));
                *out = o;
                rec += sizeof(ValueLayoutRecord) / 4;
                break;
            case LAYOUT_RECORD_SPRITE_PART:
                o = new TWindowItemTexture(reinterpret_cast<SpritePartLayoutRecord *>(rec), client);
                *out = o;
                rec += sizeof(SpritePartLayoutRecord) / 4;
                break;
            case LAYOUT_RECORD_DIRECT_SPRITE_PART:
                o = (TWindowItemTexture *)(new TWindowItemTexture(reinterpret_cast<DirectSpritePartLayoutRecord *>(rec),
                                                                  client));
                *out = o;
                rec += sizeof(DirectSpritePartLayoutRecord) / 4;
                break;
            case LAYOUT_RECORD_ITEM_LIST_ROW:
                o = (TWindowItemTexture *)(new TWindowItemIconLine(reinterpret_cast<TypeLayoutRecord *>(rec), client));
                *out = o;
                rec += sizeof(TypeLayoutRecord) / 4;
                break;
            case LAYOUT_RECORD_LABEL_VALUE_ROW:
                o = (TWindowItemTexture *)(new TWindowItemWriteMessage(reinterpret_cast<TypeLayoutRecord *>(rec),
                                                                       client));
                *out = o;
                rec += sizeof(TypeLayoutRecord) / 4;
                break;
            case LAYOUT_RECORD_HELP_ITEM_RARITY_STAR_ROW:
                o = (TWindowItemTexture *)(new TWindowItemRare(reinterpret_cast<PointLayoutRecord *>(rec), client));
                *out = o;
                rec += sizeof(PointLayoutRecord) / 4;
                break;
            case LAYOUT_RECORD_HELP_ITEM_STAT_COMPARE_ROW:
                o = (TWindowItemTexture *)(new TWindowItemParamItem(reinterpret_cast<PointLayoutRecord *>(rec),
                                                                    client));
                *out = o;
                rec += sizeof(PointLayoutRecord) / 4;
                break;
            case LAYOUT_RECORD_GAME_LIST_ROW:
                o = (TWindowItemTexture *)(new TWindowItemTeamStatus(reinterpret_cast<TypeLayoutRecord *>(rec),
                                                                     client));
                *out = o;
                rec += sizeof(TypeLayoutRecord) / 4;
                break;
            }
            out++;
        }
    }
}
