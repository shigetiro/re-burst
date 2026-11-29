// sonar-override: psov3 .text:0x8020E08C portability
// The decompilation writes the set rows' sizes as 0x44 and 0x48, the console's sizeof(FloorObjectSetRow) and
// sizeof(EnemySetRecord); the host's rows are 0x48 and 0x50, with their pointers (step 16b's E3, whose readers keep
// the host rows in ARAM). The sizes read back are sizeof's. Everything else is the game's. Retired by the
// decompilation writing the sizes as sizeof, if the function still matches.
void arrive_floor_population() {
    s32 index;
    LobbyFloorRows *floor;
    saddr bytes;
    FloorObjectSetRow *o;
    FloorSavedSetRow *r;
    s32 i;
    EnemySetRecord *e;
    FloorSavedSetRow *r2;
    s32 j;
    current_floor_object_set_rows = 0;
    current_floor_enemy_set_rows = 0;
    current_floor_object_set_count = 0;
    current_floor_enemy_set_count = 0;
    index = get_current_floor();
    floor = &floor_enemy_group_table[index];
    bytes = floor->object_count * sizeof(FloorObjectSetRow);
    if (bytes > 0) {
        bytes = (bytes + 0x1F) & ~0x1F;
        current_floor_object_set_rows = (FloorObjectSetRow *)alloc(bytes);
    }
    if (current_floor_object_set_rows != NULL) {
        floor_set_archive_pool->transfer(floor_set_archives[index].objects, current_floor_object_set_rows, bytes, 1);
        o = current_floor_object_set_rows;
        r = floor->object_rows;
        for (i = 0; i < floor->object_count; i++, o++, r++) {
            if (o->placement.entity_id == r->id) {
                o->flags = r->flags;
            }
        }
        floor->object_placement &= ~2U;
        current_floor_object_set_count = floor->object_count;
    }
    bytes = floor->enemy_count * sizeof(EnemySetRecord);
    if (bytes > 0) {
        bytes = (bytes + 0x1F) & ~0x1F;
        current_floor_enemy_set_rows = (EnemySetRecord *)alloc(bytes);
    }
    if (current_floor_enemy_set_rows != NULL) {
        floor_set_archive_pool->transfer(floor_set_archives[index].enemies, current_floor_enemy_set_rows, bytes, 1);
        e = current_floor_enemy_set_rows;
        r2 = floor->enemy_rows;
        for (j = 0; j < floor->enemy_count; j++, e++, r2++) {
            if (e->placement.id == r2->id) {
                e->flags = r2->flags;
            }
        }
        floor->enemy_placement &= ~4U;
        current_floor_enemy_set_count = floor->enemy_count;
    }
}
