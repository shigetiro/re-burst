// sonar-override: psov3 .text:0x800782B8 portability
// The ports' swaps stay swaps, as TUdpSocket_send_size.cpp says.
#include <sonar/endian.h>

int TUdpSocket::open() {
    NetworkAddress src;
    NetworkAddress dst;
    u16 pb;
    u16 pa;
    s32 i;
    src.family = 4;
    src.ipv4 = 0;
    dst.family = 4;
    dst.ipv4 = m_dst_addr.addr;
    for (i = 0; i < 30001; i++) {
    }
    pa = sl_bswap16(m_src_port);
    pb = sl_bswap16(m_dst_port);
    m_sock_fd = udp_open(&src, pa, &dst, pb, 0, handle_socket_event);
    if (m_sock_fd < 0) {
        return -1;
    }
    udp_socket_slots[m_sock_fd - 0x400] = this;
    return m_sock_fd;
}
