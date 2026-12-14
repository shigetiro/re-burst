// sonar-override: psov3 .text:0x80078110 portability
// The game gives the stack its peers' ports byte-swapped, so on the console the wire carries the swapped number. That
// swap's consumer is the stack, not the CPU, so it stays a swap where bswap_16 is the identity (bswap_16.cpp).
#include <sonar/endian.h>

short TUdpSocket::send(void *data, size_t size) {
    NetworkAddress src;
    NetworkAddress dst;
    UdpSendOptions options;
    send_buffs buffer;
    u16 port;
    dst.family = 4;
    dst.ipv4 = m_dst_addr.addr;
    get_local_ip_address((s32 *)&m_src_addr);
    src.family = 4;
    src.ipv4 = m_src_addr.addr;
    options.family = 4;
    options.ipv4[0] = 120;
    options.ipv4[1] = 0;
    options.ipv4[2] = 0;
    buffer.buff = data;
    buffer.len = size;
    port = sl_bswap16(m_dst_port);
    return udp_send(m_sock_fd, &src, &dst, port, &options, 1, &buffer);
}
