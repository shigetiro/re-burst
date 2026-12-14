// sonar-override: psov3 .text:0x8032C76C portability
// GBA JoyBoot download buffer: identical to GbaDownloadRuntime.cpp on desktop; skipped on Dreamcast (no GameCube-GBA
// link cable) to reclaim 256 KiB of stock Main RAM on Pioneer 2 entry.

void gba_download_alloc_buffer() {
    gba_download_data_buffer = NULL;
    gba_download_data_size = 0;
#if !defined(__DREAMCAST__)
    gba_download_data_buffer = static_cast<u8 *>(xmalloc(GBA_JOYBOOT_PROGRAM_SIZE_MAX));
    gba_download_data_size = 0;
#endif
}
