// sonar-override: psov3 .text:0x801F40E8 portability
// A quest's object set record holds a floor's rows as the console's game kept them live, each ending in a 4-byte slot
// for its object's pointer (FloorObjectSetRow, 0x44 bytes), which the host's pointer widens to 0x48 (step 16b's E3).
// The record's rows are counted at the console's stride and stepped into host rows with their pointers NULL
// (preburst_set_rows_step), in a block of their own, which the game's swap, numbering and load_object_set_entries then
// read, given the host rows' bytes. The quest's bytes are left as they are. Everything else is the game's. Never
// retired: the quests hold the console's rows.
#include "preburst_seam.h"
#include <stddef.h>

s32 TLobby::handle_msg_type1(s32 floor) {
    s32 type;
    s32 next_offset;
    s32 record_floor;
    s32 byte_size;
    FloorObjectSetRow *rows;
    QuestDatRecord *record;
    const s32 fields = offsetof(FloorObjectSetRow, placement) + sizeof(ObjectSetData);
    s32 n;

    if ((record = (QuestDatRecord *)quest_dat_buffer) != NULL) {
        do {
            type = record->type;
            next_offset = record->next_offset;
            record_floor = record->floor;
            byte_size = record->size;
            bswap_32((u32 *)&type);
            bswap_32((u32 *)&next_offset);
            bswap_32((u32 *)&record_floor);
            bswap_32((u32 *)&byte_size);
            if ((type == 1) && (record_floor == floor)) {
                n = (u32)byte_size / (fields + 4);
                rows = n > 0 ? (FloorObjectSetRow *)alloc(n * sizeof(FloorObjectSetRow))
                             : (FloorObjectSetRow *)(record + 1);
                if (rows == NULL) {
                    return 0;
                }
                preburst_set_rows_step(rows, record + 1, n, fields, sizeof(FloorObjectSetRow));
                convert_quest_object_rows(rows, n * sizeof(FloorObjectSetRow));
                assign_object_ids(rows, n, get_floor_area(record_floor));
                load_object_set_entries(record_floor, rows, n * sizeof(FloorObjectSetRow));
                if (n > 0) {
                    safe_free(rows);
                }
                return 1;
            }
            if (type == 0) {
                break;
            }
            record = (QuestDatRecord *)((u8 *)record + next_offset);
        } while (1);
    }
    return 0;
}
