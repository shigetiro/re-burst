// sonar-override: psov3 .text:0x8028D8B8 portability
// Character load buffer: always allocate all 4 slots (160 KiB) so Character Creator / multi-slot character loads never
// alias slots onto the same buffer.
void alloc_quest_download_buffer(void) {
    if (chr_select_load_buffer_base == 0) {
        if ((chr_select_load_buffer_base = static_cast<u8 *>(alloc(4 * CHARACTER_LOAD_SLOT_SIZE))) == NULL) return;
    }
}
