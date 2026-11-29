// sonar-override: psov3 .text:0x8010F5A0 portability
// The item loader's model buffer, 12 slots of the console's 0x2C00 bytes, is 12 of the host's,
// PREBURST_ITEM_MODEL_SLOT_BYTES: the importer lays ItemModel.afs's members out for the host
// (importer/afs.cpp, host_afs_prs_ninja), and the largest then passes 0x2C00 (preburst_ninja_afs_disc).
// TItemModelLoadTask::run_task steps the slots by the same size. Everything else is the game's. When pso-decomp names
// the slot's size once in TItemLoad.h, this and run_task become that name set for the host; never retired otherwise,
// as the host's models are larger than the console's.
#include "preburst_seam.h"

void TItemLoad::alloc_all_models() {
    item_texture_archive_loader = new ItemTextureArchiveLoader(item_texture_archive_path, 0xB5, 0x144);
    item_model_chunk_loader = new ItemModelChunkLoader(item_model_archive_path, 0xB4, 0x12F);
    item_load_model_buffer = new u8[PREBURST_ITEM_MODEL_SLOTS * PREBURST_ITEM_MODEL_SLOT_BYTES];
}
