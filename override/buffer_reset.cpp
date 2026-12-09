// sonar-override: psov3 .text:0x801A5438 portability
// Deferred packet buffer reset: matches DeferredPackets.cpp on desktop and clears the dynamically allocated size on
// Dreamcast.
#if defined(__DREAMCAST__)
#include <dolphin/os/OSAlloc.h>
#endif

void buffer_reset(void) {
    deferred_packet_buffer_used = 0;
    lbl_805D5D00 = 0;
#if defined(__DREAMCAST__)
    if (deferred_packet_buffer != NULL) {
        memset(deferred_packet_buffer, 0, OSReferentSize(deferred_packet_buffer));
    }
#else
    memset(deferred_packet_buffer, 0, DEFERRED_PACKET_BUFFER_SIZE);
#endif
    deferred_packet_buffer_state = 1;
}
