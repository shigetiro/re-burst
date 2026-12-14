// sonar-override: psov3 .text:0x80208400 portability
// The importer widens each SetDataTable*.rel's pointers for the host (importer/walk.cpp, host_set_data_table), and the
// host's tables pass the 0x24B8 bytes of the console's buffer, so the buffer is the host's,
// PREBURST_SET_DATA_TABLE_BYTES, which holds the largest of them, and the file is read when it fits it (step 16b's
// E3). Everything else is the game's. Never retired: the console's buffer holds the console's tables.
#include "preburst_seam.h"

void load_item_data() {
    MapSetModule *module;
    MapSetArea *areas;
    s32 drop_item_mode;
    void *buffer;

    forest_rel_set_data_table = 0;
    forest_rel_module = NULL;
    buffer = alloc(PREBURST_SET_DATA_TABLE_BYTES);
    forest_rel_work_buffer = buffer;
    if (buffer != NULL) {
        drop_item_mode = get_drop_item_mode();
        if (get_resource_file_size(forest_rel_filename_table[drop_item_mode]) <= PREBURST_SET_DATA_TABLE_BYTES) {
            module = (MapSetModule *)load_relocatable_file(forest_rel_filename_table[drop_item_mode],
                                                           forest_rel_work_buffer);
            forest_rel_module = module;
            if (module != NULL) {
                areas = module->areas;
                forest_rel_set_data_table = areas;
                map_set_areas = areas;
            }
        }
    }
}
