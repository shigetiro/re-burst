// sonar-override: psov3 .text:0x8024F094 portability
// The page's layout table, which the decompilation declares as words, void *TWindowDuelResult::layout_entries[140]: the
// console's column and row counts and 19 records, which init_window_layout_entries reads as a
// WindowLayoutEntriesDesc, a word at a time, each record after the one before it. On the host each void * is 8 bytes:
// the row count read the high half of the column count, 0, no entries were made, and get_array_entry(0) read through
// the null list. The table is declared here as its records, each of the type the walk reads it as, packed at 4-byte
// steps as WindowLayoutRecord.h packs them, and its pointers the console's. No rewrite types it: a table of words
// read as records of several kinds says each record's kind only in its first word (layout pass,
// pso-decomp-layout2-e8000a1d.md). Retired when the decomp declares the table as its records, as it declares
// window_fukidasi_layout_entries. Everything else is the game's.

#pragma pack(push, 4)
struct DuelResultRankingLayout {
    u32 cols;
    u32 rows;
    TextLayoutRecord record0;
    TextLayoutRecord record1;
    TextLayoutRecord record2;
    TextLayoutRecord record3;
    TextLayoutRecord record4;
    TextLayoutRecord record5;
    TextLayoutRecord record6;
    TextLayoutRecord record7;
    TextLayoutRecord record8;
    TextLayoutRecord record9;
    TextLayoutRecord record10;
    TextLayoutRecord record11;
    TextLayoutRecord record12;
    TextLayoutRecord record13;
    TextLayoutRecord record14;
    TextLayoutRecord record15;
    TextLayoutRecord record16;
    SpritePartLayoutRecord record17;
    TextLayoutRecord record18;
};
#pragma pack(pop)

static DuelResultRankingLayout duel_result_ranking_layout = {
    19, 1,
    {3, {0.0f, 0.0f}, 0.5f, 0xFFFFFFFF, 0, NULL},
    {3, {0.0f, 20.0f}, 0.5f, 0xFFFFFFFF, 0, NULL},
    {3, {75.0f, 20.0f}, 0.5f, 0xFFFFFFFF, 0, duel_result_time_separator},
    {3, {85.0f, 20.0f}, 0.5f, 0xFFFFFFFF, 0, NULL},
    {3, {380.0f, 20.0f}, 0.5f, 0xFFFFFFFF, 0, NULL},
    {3, {0.0f, 40.0f}, 0.5f, 0xFFFFFFFF, 0, NULL},
    {3, {75.0f, 40.0f}, 0.5f, 0xFFFFFFFF, 0, duel_result_time_separator},
    {3, {85.0f, 40.0f}, 0.5f, 0xFFFFFFFF, 0, NULL},
    {3, {380.0f, 40.0f}, 0.5f, 0xFFFFFFFF, 0, NULL},
    {3, {0.0f, 60.0f}, 0.5f, 0xFFFFFFFF, 0, NULL},
    {3, {75.0f, 60.0f}, 0.5f, 0xFFFFFFFF, 0, duel_result_time_separator},
    {3, {85.0f, 60.0f}, 0.5f, 0xFFFFFFFF, 0, NULL},
    {3, {380.0f, 60.0f}, 0.5f, 0xFFFFFFFF, 0, NULL},
    {3, {0.0f, 80.0f}, 0.5f, 0xFFFFFFFF, 0, NULL},
    {3, {75.0f, 80.0f}, 0.5f, 0xFFFFFFFF, 0, duel_result_time_separator},
    {3, {85.0f, 80.0f}, 0.5f, 0xFFFFFFFF, 0, NULL},
    {3, {380.0f, 80.0f}, 0.5f, 0xFFFFFFFF, 0, NULL},
    {6, {70.0f, 132.0f}, {18.0f, 18.0f}, 178.0f, 203.0f, 0.5f, (s32)0xFFFFFFFF, &hud_texlist, 0, 0x14},
    {3, {88.0f, 132.0f}, 0.5f, 0xFFFFFFFF, 0x100, NULL},
};

void TWindowDuelResult::build_ranking_page() {
    s32 i;
    s32 none;
    BattleRanking *e;
    TObjPlayer *player;
    WindowTextEntry *a;
    WindowTextEntry *b;
    WindowTextEntry *c;
    WindowTextEntry *d;
    init_window_layout_entries(&entry_list, &duel_result_ranking_layout, client_index);
    a = (WindowTextEntry *)get_array_entry(0);
    set_default_status(a, get_localized_text_entry(0x10, 0));
    b = (WindowTextEntry *)get_array_entry(0x12);
    set_default_status(b, get_localized_text_entry(0x10, 5));
    none = 1;
    e = get_battle_rankings();
    for (i = 0; i < 4; i++, e++) {
        player = (e->client_id == 0xFFFF) ? NULL : get_player_by_client_id(e->client_id);
        if (player != NULL && e->place != 0) {
            none = 0;
        }
    }
    e = get_battle_rankings();
    for (i = 0; i < 4; i++, e++) {
        a = (WindowTextEntry *)get_array_entry(i * 4 + 1);
        b = (WindowTextEntry *)get_array_entry(i * 4 + 2);
        c = (WindowTextEntry *)get_array_entry(i * 4 + 3);
        d = (WindowTextEntry *)get_array_entry(i * 4 + 4);
        player = (e->client_id == 0xFFFF) ? NULL : get_player_by_client_id(e->client_id);
        if (player == NULL) {
            a->flags |= 2;
            b->flags |= 2;
            c->flags |= 2;
            d->flags |= 2;
        } else {
            if (none) {
                set_default_status(a, get_localized_text_entry(0x10, 0xA));
            } else if (lobby_rule_settings.get_is_teams() == 1) {
                if (e->place == 0) {
                    set_default_status(a, get_localized_text_entry(0x10, 0xB));
                } else {
                    set_default_status(a, get_localized_text_entry(0x10, 0xC));
                }
            } else {
                set_default_status(a, get_localized_text_entry(0x10, e->place + 6));
            }
            set_text_entry_string(c, player->appearance.name, 0x20);
            text_builder_reset();
            text_builder_append_int(e->score);
            text_builder_append(get_localized_text_entry(0x10, 0xD));
            set_text_entry_string(d, get_shared_text_buffer(), 0x20);
            measure_message_text_width_default(d);
            d->x = (372.0f) - d->width;
        }
    }
}
