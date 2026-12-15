// sonar-override: psov3 .text:0x801DE910 change
// Online split-screen: route companion deferred packets (when m_handle_pings_only is active during floor loads)
// into per-companion queues instead of Seat 0's global deferred_packet_buffer.
#include "online_split.h"

void TProtocol::parse_packet() {
    const int max_packet_size = sizeof(union packet);
    while (!is_empty()) {
        m_packet.bytes[m_packet_offset++] = next();
        if (m_packet_offset == sizeof(packet_header)) {
            if (m_is_encrypted) {
                m_recv_crypt.encrypt(&m_packet.pkt.header, sizeof(packet_header));
            }
            const int &packet_size = m_packet_size = to_be_uint16_t(m_packet.pkt.header.size);
            if (packet_size > max_packet_size || !packet_size) {
                m_packet_size = 0;
                m_packet_offset = 0;
                m_is_invalid_packet = true;
                break;
            }
        }

        if (m_packet_size > 0 && m_packet_offset >= m_packet_size) {
            const int pkt_size = m_packet_size;
            if (m_is_encrypted) {
                m_recv_crypt.encrypt(&m_packet.pkt.data, pkt_size - sizeof(packet_header));
            }
            union packet *pkt = &m_packet;
            m_packet_size = 0;
            m_packet_offset = 0;
            if (m_handle_pings_only) {
                if (pkt->pkt.header.command == CMD_1D_PING) {
                    if (!handle_command(pkt)) {
                        continue;
                    } else {
                        break;
                    }
                } else if (online_split_is_companion_protocol(this)) {
                    online_split_defer_packet(this, pkt, pkt_size);
                } else {
                    copy_packet(pkt);
                }
            } else if (handle_command(pkt)) {
                break;
            }
        }
    }
}
