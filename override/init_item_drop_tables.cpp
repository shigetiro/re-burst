// sonar-override: psov3 .text:0x8020E228 portability
// The decompilation clears floor_enemy_group_table by 0x1B0 bytes, the console's 18 LobbyFloorRows of 0x18; the
// host's rows are 0x20, with their two pointers (step 16b's E3), so the size is the table's. Everything else is the
// game's. Retired by the decompilation writing the size as sizeof(floor_enemy_group_table), if the function still
// matches.
void init_item_drop_tables(void) {
    s32 i;
    s32 k;

    floor_set_flags = 0;
    object_set_row_buffer = 0;
    enemy_set_row_buffer = 0;
    floor_set_archive_pool = 0;
    floor_saved_row_heap = 0;
    floor_set_archive_pool = new AramPool(item_drop_memory_pool_ar_addr, item_drop_memory_pool_size, 0x40);
    for (i = 0; i < 18; i++) {
        floor_set_archives[i].objects = NULL;
        floor_set_archives[i].enemies = NULL;
    }
    floor_saved_row_heap = new THeap(0xA000, 0x20);
    memset(floor_enemy_group_table, 0, sizeof(floor_enemy_group_table));
    memset(floor_object_set_counts, 0, 0x48);
    memset(floor_enemy_set_counts, 0, 0x48);
    memset(TLobby__data_80513D10, 0, 0x24);
    quest_object_entries = (QuestObjectEntry *)alloc_zeroed_array(0xBA0, sizeof(QuestObjectEntry));
    enemy_state_records = (EnemyStateRecord *)alloc_zeroed_array(0xB50, sizeof(EnemyStateRecord));
    k = 0;
    for (i = 0; i < 0xBA0; i++) {
        quest_object_entries[i].drop_id_base = k++ + 0x100;
    }
    for (i = 0; i < 0xB50; i++) {
        enemy_state_records[i].drop_id = k++ + 0x100;
    }
    object_condition_count = 0;
    enemy_condition_count = 0;
    floor_decoration_rows = 0;
    floor_decoration_rows_b = NULL;
    floor_decoration_row_count = 0;
    floor_decoration_row_count_b = 0;
    lbl_805D6100 = 0;
}
