// sonar-override: psov3 .text:0x8020B970 portability
// The decompilation writes the object set row's size as 68, the console's sizeof(FloorObjectSetRow); the host's row
// is 0x48, with its pointer (step 16b's E3, whose readers hand the host rows' bytes). The count is sizeof's, so the
// floor's saved rows and the block kept in ARAM are the host rows'. Everything else is the game's. Retired by the
// decompilation writing the size as sizeof(FloorObjectSetRow), if the function still matches.
s32 TLobby::load_floor_enemy_group_entries(s32 idx, FloorObjectSetRow *src, u32 size) {
    if (floor_saved_row_heap != 0 && floor_set_archive_pool != 0) {
    uaddr sz = size;
    s32 n = sz / sizeof(FloorObjectSetRow);
    LobbyFloorRows *t = &floor_enemy_group_table[idx];
    FloorObjectSetRow *s;
    FloorSavedSetRow *d;
    s32 i;
    void *buf;
    t->object_count = 0;
    s = src;
    for (i = 0; i < n; i++) {
        if (s->type != -1) {
            t->object_count++;
        }
        s++;
    }
    t->object_rows = (FloorSavedSetRow *)floor_saved_row_heap->heap_alloc(t->object_count * 8);
    memset(t->object_rows, 0, t->object_count * 8);
    s = src;
    d = t->object_rows;
    for (i = 0; i < n; i++) {
        if (s->type != -1) {
            d->id = s->placement.entity_id;
            d->room = s->placement.room;
            d->wave = s->placement.wave;
            d++;
        }
        s++;
    }
    if (floor_set_archives[idx].objects != NULL) {
        floor_set_archive_pool->free(floor_set_archives[idx].objects);
    }
    floor_set_archives[idx].objects = floor_set_archive_pool->alloc(sz);
    if ((uaddr)src & 0x1F) {
        buf = alloc(sz);
        memcpy(buf, src, sz);
        if (floor_set_archives[idx].objects != NULL) {
            floor_set_archive_pool->transfer(buf, floor_set_archives[idx].objects, sz, 0);
        }
        safe_free(buf);
    } else if (floor_set_archives[idx].objects != NULL) {
        floor_set_archive_pool->transfer(src, floor_set_archives[idx].objects, sz, 0);
    }
    return 1;
    }
    return 0;
}
