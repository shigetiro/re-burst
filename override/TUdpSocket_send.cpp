// sonar-override: psov3 .text:0x800781B8 portability
// The port's swap stays a swap, as TUdpSocket_send_size.cpp says.
#include <sonar/endian.h>

short TUdpSocket::send(u8 *data) {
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
    options.ipv4[0] = 0x78;
    options.ipv4[1] = 0;
    options.ipv4[2] = 0;
    buffer.buff = data;
    buffer.len = strlen((const char *)data);
    port = sl_bswap16(m_dst_port);
    return udp_send(m_sock_fd, &src, &dst, port, &options, 1, &buffer);
}
