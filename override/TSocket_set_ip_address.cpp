// sonar-override: psov3 .text:0x80078D24 portability
// The original reverses the number's bytes by index into the address, which on the console stores the number's
// little-endian bytes: the address's network order, from a number bswap_32 took from little-endian data. It stores
// those bytes on any host.
#include <sonar/endian.h>

void TSocket::set_ip_address(u32 addr) {
    sl_store_le32(m_dst_addr.addr_bytes, addr);
}
