// sonar-override: psov3 .text:0x80208340 portability
// The importer widens each SetDataTable*.rel's pointers for the host (importer/walk.cpp, host_set_data_table), and the
// host's tables pass the 0x24B8 bytes of the console's buffer, so the file is read when it fits the host's buffer,
// PREBURST_SET_DATA_TABLE_BYTES, which load_item_data allocates (step 16b's E3). Everything else is the game's.
// Never retired: the console's buffer holds the console's tables.
#include "preburst_seam.h"

void update_drop_item() {
    MapSetModule *module;
    MapSetArea *areas;
    s32 drop_item_mode;

    forest_rel_set_data_table = 0;
    forest_rel_module = NULL;
    if (forest_rel_work_buffer != NULL) {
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
