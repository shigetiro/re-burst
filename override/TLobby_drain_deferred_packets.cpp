// sonar-override: psov3 .text:0x801A5350 portability
// Deferred packet drain: matches DeferredPackets.cpp on desktop and bounds against the allocated size on Dreamcast.
#if defined(__DREAMCAST__)
#include <dolphin/os/OSAlloc.h>
#endif

void TLobby::drain_deferred_packets() {
    deferred_packet_buffer_used = 0;
    deferred_packet_buffer_state = 2;
    s32 i;
#if defined(__DREAMCAST__)
    const s32 cap = deferred_packet_buffer != NULL ? (s32)OSReferentSize(deferred_packet_buffer) : 0;
#else
    const s32 cap = DEFERRED_PACKET_BUFFER_SIZE;
#endif
    while ((i = deferred_packet_buffer_used) < cap) {
        packet *p;
        u16 n;
        p = (packet *)(deferred_packet_buffer + i);
        n = (u16)to_be_uint16_t(p->pkt.header.size);
        if (p->pkt.header.command == 0) {
            break;
        }
        protocol_instance->handle_command(p);
        deferred_packet_buffer_used += n;
    }
}
