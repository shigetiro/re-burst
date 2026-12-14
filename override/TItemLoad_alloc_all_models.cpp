// sonar-override: psov3 .text:0x8010F5A0 portability
// Item model buffer: allocates 12 slots (132 KiB) on desktop; on Dreamcast allocates 6 slots (66 KiB) in single-player
// offline mode (matching 1 player's equipped weapon/shield/mag + floor items) and 12 slots in multiplayer/online mode.
void TItemLoad::alloc_all_models() {
    item_texture_archive_loader = new ItemTextureArchiveLoader(item_texture_archive_path, 181, 324);
    item_model_chunk_loader = new ItemModelChunkLoader(item_model_archive_path, 180, 303);
#if defined(__DREAMCAST__)
    const u32 slots = (TLobby::get_registered_player_count() > 1) ? (u32)ITEM_MODEL_SLOT_COUNT : 6u;
    item_load_model_buffer = new u8[slots * ITEM_MODEL_SLOT_SIZE];
#else
    item_load_model_buffer = new u8[ITEM_MODEL_SLOT_COUNT * ITEM_MODEL_SLOT_SIZE];
#endif
}
