// sonar-override: psov3 .text:0x8020AB50 portability
// A set file holds a floor's rows as the console's game kept them live, each ending in a 4-byte slot for its enemy's
// pointer (EnemySetRecord, 0x48 bytes), which the host's pointer widens to 0x50 (step 16b's E3). The file is read into
// the set buffer whole, as before, and its rows are counted at the console's stride and stepped into host rows with
// their pointers NULL (preburst_set_rows_step), in a block of their own, which the game's swap, numbering and
// init_floor_enemy_count then read, given the host rows' bytes. Everything else is the game's. Never retired: the
// disc's files hold the console's rows.
#include "preburst_seam.h"

s32 load_area_enemy_set(s32 floor, s32 area, s32 terrain, s32 entities) {
    char buf[40];
    const char *filename;
    s32 size;
    EnemySetRecord *p;
    s32 count;
    s32 i;
    MapSetVariant *t2;
    MapSetEntry *t3;
    const s32 fields = offsetof(EnemySetRecord, placement) + sizeof(EnemyPlacement);
    EnemySetRecord *rows;
    t2 = map_set_areas[area].variants;
    if (t2 == NULL || map_set_areas[area].count - 1 < terrain) {
        file_debug_printf("NOT FOUND SET");
        return 0;
    }
    t3 = t2[terrain].entries;
    if (t3 == NULL || t2[terrain].count - 1 < entities) {
        file_debug_printf("NOT FOUND SET");
        return 0;
    }
    filename = t3[entities].enemy_set_name;
    if (area == AREA_PIONEER2_EP1 || area == AREA_PIONEER2_EP2) {
        switch (get_game_play_mode()) {
        case GAME_PLAY_MODE_NORMAL:
            replace_file_extension(buf, (char *)filename, "e.dat");
            break;
        case GAME_PLAY_MODE_CHALLENGE:
            replace_file_extension(buf, (char *)filename, "e_c1.dat");
            break;
        case GAME_PLAY_MODE_BATTLE:
            replace_file_extension(buf, (char *)filename, "e_d.dat");
            break;
        }
    } else {
        replace_file_extension(buf, (char *)filename, "e.dat");
    }
    size = read_disc_file(buf, map_set_file_buffer);
    if (size < 0) {
        return 0;
    }
    if (size > map_set_file_buffer_size) {
        return 0;
    }
    count = (u32)size / (fields + 4);
    rows = count > 0 ? (EnemySetRecord *)alloc(count * sizeof(EnemySetRecord)) : enemy_set_rows();
    if (rows == NULL) {
        return 0;
    }
    preburst_set_rows_step(rows, map_set_file_buffer, count, fields, sizeof(EnemySetRecord));
    p = rows;
    for (i = 0; i < count; i++, p++) {
        bswap_enemy_set_row(p);
        p->flags = 0;
    }
    reserve_enemy_set_actor_ids(rows, count, area);
    TLobby::init_floor_enemy_count(floor, rows, count * sizeof(EnemySetRecord));
    if (count > 0) {
        safe_free(rows);
    }
    return 1;
}
