// sonar-override: psov3 .text:0x8020AD40 portability
// A set file holds a floor's rows as the console's game kept them live, each ending in a 4-byte slot for its object's
// pointer (FloorObjectSetRow, 0x44 bytes), which the host's pointer widens to 0x48 (step 16b's E3). The file is read
// into the set buffer whole, as before, and its rows are counted at the console's stride and stepped into host rows
// with their pointers NULL (preburst_set_rows_step), in a block of their own, which the game's swap, numbering and
// load_object_set_entries then read, given the host rows' bytes. Everything else is the game's. Never retired: the
// disc's files hold the console's rows.
#include "preburst_seam.h"

s32 load_area_object_set(s32 floor, s32 area, s32 terrain, s32 entities) {
    char name[32];
    MapSetVariant *subs;
    MapSetEntry *items;
    const char *filename;
    s32 len;
    FloorObjectSetRow *r;
    s32 n;
    s32 i;
    const s32 fields = offsetof(FloorObjectSetRow, placement) + sizeof(ObjectSetData);
    FloorObjectSetRow *rows;
    subs = map_set_areas[area].variants;
    if (subs == NULL || map_set_areas[area].count - 1 < terrain) {
        file_debug_printf("NOT FOUND SET");
        return 0;
    }
    items = subs[terrain].entries;
    if (items == NULL || subs[terrain].count - 1 < entities) {
        file_debug_printf("NOT FOUND SET");
        return 0;
    }
    filename = items[entities].object_set_name;
    if (area == AREA_PIONEER2_EP1 || area == AREA_PIONEER2_EP2) {
        switch (get_game_play_mode()) {
        case GAME_PLAY_MODE_NORMAL:
            replace_file_extension(name, (char *)filename, "o.dat");
            break;
        case GAME_PLAY_MODE_CHALLENGE:
            replace_file_extension(name, (char *)filename, "o_c1.dat");
            break;
        case GAME_PLAY_MODE_BATTLE:
            replace_file_extension(name, (char *)filename, "o_d.dat");
            break;
        }
    } else {
        replace_file_extension(name, (char *)filename, "o.dat");
    }
    len = read_disc_file(name, map_set_file_buffer);
    if (len < 0) {
        return 0;
    }
    if (len > map_set_file_buffer_size) {
        return 0;
    }
    n = len / (fields + 4);
    rows = n > 0 ? (FloorObjectSetRow *)alloc(n * sizeof(FloorObjectSetRow)) : object_set_rows();
    if (rows == NULL) {
        return 0;
    }
    preburst_set_rows_step(rows, map_set_file_buffer, n, fields, sizeof(FloorObjectSetRow));
    r = rows;
    for (i = 0; i < n; i++, r++) {
        swap_object_row_endian(r);
        r->flags = 0;
    }
    assign_object_ids(rows, n, area);
    TLobby::load_object_set_entries(floor, rows, n * sizeof(FloorObjectSetRow));
    if (n > 0) {
        safe_free(rows);
    }
    return 1;
}
