// sonar-override: psov3 .text:0x80234F90 portability
// The game swaps its telepipe packet to the wire's order in place before it sends it, its 16-bit and 32-bit swaps the
// identity on the host (sonarlib's docs/porting.md, the game's own byte swaps). The room id is the exception: the
// console swaps only its first two bytes, as 16 bits, so the wire holds the u32's high half little-endian and its low
// half big-endian. The host's u32 lies little-endian, so the identity would send its halves the other way round; the
// room id is stored in the console's wire bytes by value instead, and its receiver reads them back so
// (override/G_SetTelepipeState_6x68_bswap.cpp). The other fields are the game's swaps. Retired when the decomp swaps
// the room id by value (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
#include <sonar/endian.h>

void G_SetTelepipeState_6x68::send() {
    u8 *room = (u8 *)&state.room_id;
    const u32 room_id = state.room_id;
    header.bswap();
    bswap_16(&state.owner_client_id);
    bswap_16((u16 *)&state.floor);
    sl_store_le16(room, (u16)(room_id >> 16));
    sl_store_be16(room + 2, (u16)room_id);
    bswap_32((u32 *)&state.pos.x);
    bswap_32((u32 *)&state.pos.y);
    bswap_32((u32 *)&state.pos.z);
    bswap_32(&state.angle_y);
    send_subcommand(this);
}
