// sonar-override: psov3 .text:0x8020D9A0 portability
// A decoration file holds a room's rows as the console's game kept them live, each ending in a 4-byte slot for its
// object's pointer (FloorObjectSetRow, 0x44 bytes), which the host's pointer widens to 0x48 (step 16b's E3). The rows
// are counted at the console's stride, the file is read into a block of its size, and its rows are stepped into the
// host's rows with their pointers NULL (preburst_set_rows_step) before the game's swap and marks. Everything else is
// the game's. Never retired: the disc's files hold the console's rows.
#include "preburst_seam.h"

s32 load_map_decoration_rows(s32 map, s32 grp, s32 room) {
    MapSetEntry *r;
    s32 i;
    s32 size;
    char path[0x20];
    const s32 fields = offsetof(FloorObjectSetRow, placement) + sizeof(ObjectSetData);
    void *console;
    if (map_set_areas[map].variants == NULL || map_set_areas[map].count - 1 < grp) {
        return 0;
    }
    r = map_set_areas[map].variants[grp].entries;
    if (r == NULL || map_set_areas[map].variants[grp].count - 1 < room) {
        return 0;
    }
    if (is_online_ready() != 0) {
        replace_file_extension(path, (char *)r->decoration_set_name, decoration_file_suffix_online);
    } else {
        replace_file_extension(path, (char *)r->decoration_set_name, decoration_file_suffix_offline);
    }
    size = get_resource_file_size(path);
    if (size < 0) {
        return 0;
    }
    floor_decoration_row_count = (u32)size / (fields + 4);
    if ((floor_decoration_rows = new FloorObjectSetRow[floor_decoration_row_count]) == 0) {
        return 0;
    }
    if (floor_decoration_row_count > 0) {
        if ((console = alloc(size)) == NULL) {
            return 0;
        }
        read_disc_file(path, console);
        preburst_set_rows_step(floor_decoration_rows, console, floor_decoration_row_count, fields,
                               sizeof(FloorObjectSetRow));
        safe_free(console);
    }
    for (i = 0; i < floor_decoration_row_count; i++) {
        swap_object_row_endian(&floor_decoration_rows[i]);
        floor_decoration_rows[i].flags = 0;
        floor_decoration_rows[i].placement.entity_id = 0xFFFF;
        floor_decoration_rows[i].placement.set_index = -1;
    }
    return 1;
}
