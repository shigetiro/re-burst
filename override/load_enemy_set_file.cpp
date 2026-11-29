// sonar-override: psov3 .text:0x8020A768 portability
// A set file holds a floor's rows as the console's game kept them live, each ending in a 4-byte slot for its enemy's
// pointer (EnemySetRecord, 0x48 bytes), which the host's pointer widens to 0x50 (step 16b's E3). The file is read into
// the set buffer whole, as before, and its rows are counted at the console's stride and stepped into host rows with
// their pointers NULL (preburst_set_rows_step), in a block of their own, which the game's swap, numbering and
// init_floor_enemy_count then read, given the host rows' bytes. Everything else is the game's. Never retired: the
// disc's files hold the console's rows.
#include "preburst_seam.h"

s32 load_enemy_set_file(s32 idx, const char *filename) {
    LoadEnemySetFileName name;
    s32 size;
    EnemySetRecord *p;
    s32 n;
    s32 i;
    s32 floor;
    const s32 fields = offsetof(EnemySetRecord, placement) + sizeof(EnemyPlacement);
    EnemySetRecord *rows;
    replace_file_extension((char *)&name, (char *)filename, "e.dat");
    size = read_disc_file(name.s, map_set_file_buffer);
    if (size < 0) {
        return 0;
    }
    if (size > map_set_file_buffer_size) {
        return 0;
    }
    n = size / (fields + 4);
    rows = n > 0 ? (EnemySetRecord *)alloc(n * sizeof(EnemySetRecord)) : (EnemySetRecord *)map_set_file_buffer;
    if (rows == NULL) {
        return 0;
    }
    preburst_set_rows_step(rows, map_set_file_buffer, n, fields, sizeof(EnemySetRecord));
    p = rows;
    for (i = 0; i < n; i++, p++) {
        bswap_enemy_set_row(p);
        p->flags = 0;
    }
    floor = get_floor_area(idx);
    reserve_enemy_set_actor_ids((u8 *)rows, n, floor);
    TLobby::init_floor_enemy_count(idx, (u8 *)rows, n * sizeof(EnemySetRecord));
    if (n > 0) {
        safe_free(rows);
    }
    return 1;
}
