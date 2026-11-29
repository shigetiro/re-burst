// sonar-override: psov3 .text:0x8020B7C4 portability
// The decompilation writes the enemy set row's size as 72, the console's sizeof(EnemySetRecord); the host's row is
// 0x50, with its pointer (step 16b's E3, whose readers hand the host rows' bytes). The count is sizeof's, so the
// floor's saved rows and the block kept in ARAM are the host rows'. Everything else is the game's. Retired by the
// decompilation writing the size as sizeof(EnemySetRecord), if the function still matches.
s32 init_quest_floor_enemies(s32 idx, EnemySetRecord *src, u32 size) {
    if (floor_saved_row_heap != 0 && floor_set_archive_pool != 0) {
    uaddr sz = size;
    s32 n = (0, sz / sizeof(EnemySetRecord));
    LobbyFloorRows *t = &floor_enemy_group_table[idx];
    EnemySetRecord *s;
    FloorSavedSetRow *d;
    s32 i;
    void *buf;
    t->enemy_count = 0;
    s = src;
    for (i = 0; i < n; i++) {
        if (s->type != -1) {
            t->enemy_count++;
        }
        s++;
    }
    t->enemy_rows = (FloorSavedSetRow *)floor_saved_row_heap->heap_alloc(t->enemy_count * 8);
    memset(t->enemy_rows, 0, t->enemy_count * 8);
    s = src;
    d = t->enemy_rows;
    for (i = 0; i < n; i++) {
        if (s->type != -1) {
            d->id = s->placement.id;
            d->room = s->placement.room;
            d->wave = s->placement.wave;
            d++;
        }
        s++;
    }
    if (floor_set_archives[idx].enemies != NULL) {
        floor_set_archive_pool->free(floor_set_archives[idx].enemies);
    }
    floor_set_archives[idx].enemies = floor_set_archive_pool->alloc(sz);
    if ((uaddr)src & 0x1F) {
        buf = alloc(sz);
        memcpy(buf, src, sz);
        if (floor_set_archives[idx].enemies != NULL) {
            floor_set_archive_pool->transfer(buf, floor_set_archives[idx].enemies, sz, 0);
        }
        safe_free(buf);
    } else if (floor_set_archives[idx].enemies != NULL) {
        floor_set_archive_pool->transfer(src, floor_set_archives[idx].enemies, sz, 0);
    }
    return 1;
    }
    return 0;
}
