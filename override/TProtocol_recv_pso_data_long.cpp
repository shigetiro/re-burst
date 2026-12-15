// sonar-override: psov3 .text:0x801DD360 change
// Online split-screen: Seat 0 acts as World Sink (dropping local companion 0x6C echoes); companion seats drop
// duplicate 0x6C broadcasts and dispatch targeted 0x6D packets inside ActiveSeatScope(seat).
#include "online_split.h"

void TProtocol::recv_pso_data_long(packet &pkt) {
    TRecvPsoDataLong &tmp = as(TRecvPsoDataLong &, pkt);
    tmp.bswap();
    const u8 outer_cmd = tmp.header.command;
    const int payload_size = (int)tmp.header.size - (int)sizeof(packet_header);
    if (online_split_dispatch_inbound_6x(this, outer_cmd, tmp.data.bytes, payload_size)) {
        return;
    }
    recv_pso_data_buf(tmp.data.bytes, payload_size);
}
