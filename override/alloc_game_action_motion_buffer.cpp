// sonar-override: psov3 .text:0x802A7674 portability
// Game action motion buffer: allocates 4 player sets (1 MiB) on desktop; on Dreamcast allocates 1 set (256 KiB) in
// single-player offline mode and 2 sets (512 KiB) in multiplayer/online mode, reclaiming 512-768 KiB of Main RAM.
void alloc_game_action_motion_buffer() {
#if defined(__DREAMCAST__)
    const u32 bytes = (TLobby::get_registered_player_count() > 1) ? 0x80000u : 0x40000u;
    game_action_motion_buffer = new u8[bytes];
#else
    game_action_motion_buffer = new u8[0x100000];
#endif
}
