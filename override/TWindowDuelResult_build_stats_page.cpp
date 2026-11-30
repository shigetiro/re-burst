// sonar-override: psov3 .text:0x8024EF40 portability
// The page's layout table, which the decompilation declares as words, void *duel_result_window_layout_table[119]: the
// console's column and row counts and 16 records, which init_window_layout_entries reads as a
// WindowLayoutEntriesDesc, a word at a time, each record after the one before it. On the host each void * is 8 bytes:
// the row count read the high half of the column count, 0, no entries were made, and get_array_entry(0) read through
// the null list. The table is declared here as its records, each of the type the walk reads it as, packed at 4-byte
// steps as WindowLayoutRecord.h packs them, and its pointers the console's. No rewrite types it: a table of words
// read as records of several kinds says each record's kind only in its first word (layout pass,
// pso-decomp-layout2-e8000a1d.md). Retired when the decomp declares the table as its records, as it declares
// window_fukidasi_layout_entries. Everything else is the game's.

#pragma pack(push, 4)
struct DuelResultStatsLayout {
    u32 cols;
    u32 rows;
    TextLayoutRecord record0;
    TextLayoutRecord record1;
    TextLayoutRecord record2;
    TextLayoutRecord record3;
    ValueLayoutRecord record4;
    TextLayoutRecord record5;
    TextLayoutRecord record6;
    ValueLayoutRecord record7;
    TextLayoutRecord record8;
    TextLayoutRecord record9;
    ValueLayoutRecord record10;
    TextLayoutRecord record11;
    TextLayoutRecord record12;
    ValueLayoutRecord record13;
    SpritePartLayoutRecord record14;
    TextLayoutRecord record15;
};
#pragma pack(pop)

static DuelResultStatsLayout duel_result_stats_layout = {
    16, 1,
    {3, {0.0f, 0.0f}, 0.5f, 0xFFFFFFFF, 0, NULL},
    {3, {0.0f, 20.0f}, 0.5f, 0xFFFFFFFF, 0, NULL},
    {3, {0.0f, 40.0f}, 0.5f, 0xFFFFFFFF, 0, NULL},
    {3, {270.0f, 40.0f}, 0.5f, 0xFFFFFFFF, 0, duel_result_time_separator},
    {4, {380.0f, 40.0f}, 0.5f, 0xFFFFFFFF, 0, 0},
    {3, {0.0f, 60.0f}, 0.5f, 0xFFFFFFFF, 0, NULL},
    {3, {270.0f, 60.0f}, 0.5f, 0xFFFFFFFF, 0, duel_result_time_separator},
    {4, {380.0f, 60.0f}, 0.5f, 0xFFFFFFFF, 0, 0},
    {3, {0.0f, 80.0f}, 0.5f, 0xFFFFFFFF, 0, NULL},
    {3, {270.0f, 80.0f}, 0.5f, 0xFFFFFFFF, 0, duel_result_time_separator},
    {4, {380.0f, 80.0f}, 0.5f, 0xFFFFFFFF, 0, 0},
    {3, {0.0f, 100.0f}, 0.5f, 0xFFFFFFFF, 0, NULL},
    {3, {270.0f, 100.0f}, 0.5f, 0xFFFFFFFF, 0, duel_result_time_separator},
    {4, {380.0f, 100.0f}, 0.5f, 0xFFFFFFFF, 0, 0},
    {6, {70.0f, 132.0f}, {18.0f, 18.0f}, 178.0f, 203.0f, 0.5f, (s32)0xFFFFFFFF, &hud_texlist, 0, 0x14},
    {3, {88.0f, 132.0f}, 0.5f, 0xFFFFFFFF, 0x100, NULL},
};

void TWindowDuelResult::build_stats_page() {
    s32 vals[4];
    TObjPlayer *pl;
    s32 i;
    WindowTextEntry *a;
    TWindowLayoutNumber *b;
    WindowTextEntry *c;
    init_window_layout_entries(&entry_list, &duel_result_stats_layout, client_index);
    a = (WindowTextEntry *)get_array_entry(0);
    set_default_status(a, get_localized_text_entry(0x10, 0));
    c = (WindowTextEntry *)get_array_entry(0xF);
    set_default_status(c, get_localized_text_entry(0x10, 5));
    pl = get_player_by_client_id(client_index);
    if (pl != 0) {
        set_text_entry_string((WindowTextEntry *)(get_array_entry(1)), pl->appearance.name, 0x20);
        vals[0] = pl->battle_score.kills.get_total();
        vals[1] = pl->battle_score.deaths.get_total();
        vals[2] = pl->battle_score.damage_given.get_total();
        vals[3] = pl->battle_score.damage_taken.get_total();
        for (i = 0; i < 4; i++) {
            a = (WindowTextEntry *)get_array_entry(i * 3 + 2);
            b = static_cast<TWindowLayoutNumber *>(get_array_entry(i * 3 + 4));
            set_default_status(a, get_localized_text_entry(0x10, i + 1));
            b->value = vals[i];
        }
    }
}
