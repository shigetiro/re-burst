// sonar-override: psov3 .text:0x8011D3B8 portability
// ItemKT.afs's partition record, which ADXF fills with the archive's name and its 379 members' sector counts, is the
// host's size, ADXF_CALC_PTINFO_SIZE(0x17B): the console's 0x40C is that size for the console's record, whose first
// field, next, is a 4-byte pointer, and the host's record is 4 bytes longer (step 16b's E5, as AfsPartition sizes its
// record, TItemLoad.cpp:250). Everything else is the game's. Retired when pso-decomp writes the 0x40C as
// ADXF_CALC_PTINFO_SIZE(0x17B) in TItemTexLoad.cpp, as its #424 did for the maker's records.
void load_item_kt_afs(void) {
    item_texture_afs_work_buffer = ::operator new[](ADXF_CALC_PTINFO_SIZE(0x17B));
    item_texture_filename_buffer = new char[0x1C];
    strncpy(item_texture_filename_buffer, item_kt_archive_filename, 0x1C);
    open_afs_file_wait_render(0xB8, item_kt_archive_filename, item_texture_afs_work_buffer, 0);
}
