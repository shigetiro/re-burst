// sonar-override: psov3 .text:0x8028D8B8 portability
// Character load buffer: allocates 4 player slots (160 KiB) on desktop; on Dreamcast allocates 1 slot (40 KiB) in
// single-player offline mode and 2 slots (80 KiB) in multiplayer/online mode, reclaiming 80-120 KiB of Main RAM.
void alloc_quest_download_buffer(void) {
    if (chr_select_load_buffer_base == 0) {
#if defined(__DREAMCAST__)
        const u32 slots = (TLobby::get_game_mode() > 1) ? 2u : 1u;
        if ((chr_select_load_buffer_base = static_cast<u8 *>(alloc(slots * CHARACTER_LOAD_SLOT_SIZE))) == NULL) return;
#else
        if ((chr_select_load_buffer_base = static_cast<u8 *>(alloc(4 * CHARACTER_LOAD_SLOT_SIZE))) == NULL) return;
#endif
    }
}
