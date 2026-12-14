// sonar-override: psov3 .text:0x801A54A4 portability
// Deferred network packet work buffer: allocates 64 KiB on desktop; on Dreamcast allocates 256 bytes in offline mode
// (where no network packets are queued) and 8 KiB online, reclaiming ~64 KiB of permanent Main RAM.
void alloc_work_buffer(void) {
    deferred_packet_buffer_used = 0;
    lbl_805D5D00 = 0;
    deferred_packet_buffer_state = 0;
#if defined(__DREAMCAST__)
    const u32 bytes = (TLobby::get_registered_player_count() > 1) ? 8192u : 256u;
    deferred_packet_buffer = new u8[bytes];
    if (deferred_packet_buffer != NULL) {
        memset(deferred_packet_buffer, 0, bytes);
    }
#else
    deferred_packet_buffer = new u8[DEFERRED_PACKET_BUFFER_SIZE];
    memset(deferred_packet_buffer, 0, DEFERRED_PACKET_BUFFER_SIZE);
#endif
}
