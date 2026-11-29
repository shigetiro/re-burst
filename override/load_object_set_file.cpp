// sonar-override: psov3 .text:0x8020A834 portability
// A set file holds a floor's rows as the console's game kept them live, each ending in a 4-byte slot for its object's
// pointer (FloorObjectSetRow, 0x44 bytes), which the host's pointer widens to 0x48 (step 16b's E3). The file is read
// into the set buffer whole, as before, and its rows are counted at the console's stride and stepped into host rows
// with their pointers NULL (preburst_set_rows_step), in a block of their own, which the game's swap, numbering and
// load_object_set_entries then read, given the host rows' bytes. Everything else is the game's. Never retired: the
// disc's files hold the console's rows.
#include "preburst_seam.h"

s32 load_object_set_file(s32 idx, const char *filename) {
    LoadObjectSetFileName name;
    s32 size;
    FloorObjectSetRow *p;
    s32 n;
    s32 i;
    saddr floor;
    const s32 fields = offsetof(FloorObjectSetRow, placement) + sizeof(ObjectSetData);
    FloorObjectSetRow *rows;
    replace_file_extension(name.s, (char *)filename, "o.dat");
    size = read_disc_file(name.s, map_set_file_buffer);
    if (size < 0) {
        return 0;
    }
    if (size > map_set_file_buffer_size) {
        return 0;
    }
    n = size / (fields + 4);
    rows = n > 0 ? (FloorObjectSetRow *)alloc(n * sizeof(FloorObjectSetRow)) : object_set_rows();
    if (rows == NULL) {
        return 0;
    }
    preburst_set_rows_step(rows, map_set_file_buffer, n, fields, sizeof(FloorObjectSetRow));
    p = rows;
    for (i = 0; i < n; i++, p++) {
        swap_object_row_endian(p);
        p->flags = 0;
    }
    floor = get_floor_area(idx);
    assign_object_ids(rows, n, floor);
    TLobby::load_object_set_entries(idx, (u8 *)rows, n * sizeof(FloorObjectSetRow));
    if (n > 0) {
        safe_free(rows);
    }
    return 1;
}
