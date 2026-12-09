// sonar-override: psov3 .text:0x801A53D0 portability
// Deferred packet copy: matches DeferredPackets.cpp on desktop and bounds against the allocated size on Dreamcast.
#if defined(__DREAMCAST__)
#include <dolphin/os/OSAlloc.h>
#endif

void copy_packet(packet *pkt) {
    s32 len;
#if defined(__DREAMCAST__)
    const s32 cap = deferred_packet_buffer != NULL ? (s32)OSReferentSize(deferred_packet_buffer) : 0;
#else
    const s32 cap = DEFERRED_PACKET_BUFFER_SIZE;
#endif
    len = (u16) to_be_uint16_t(pkt->pkt.header.size);
    if (deferred_packet_buffer_used + len <= cap) {
        memcpy(deferred_packet_buffer + deferred_packet_buffer_used, pkt, len);
        deferred_packet_buffer_used += len;
    }
}
