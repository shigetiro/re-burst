// sonar-override: psov3 .text:0x80234FC4 portability
// A received telepipe packet, swapped from the wire's order in place by handle_6x68_set_telepipe_state, its 16-bit and
// 32-bit swaps the identity on the host (sonarlib's docs/porting.md, the game's own byte swaps). The room id is the
// exception: the console swaps only its first two bytes, as 16 bits, so the wire holds the u32's high half
// little-endian and its low half big-endian, and the identity would read its halves the other way round on the
// little-endian host. The room id is read from those bytes by value instead. Only the receiver calls this here: the
// sender stores the wire bytes itself (override/G_SetTelepipeState_6x68_send.cpp), as the host's two directions differ.
// Retired when the decomp swaps the room id by value (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
#include <sonar/endian.h>

void G_SetTelepipeState_6x68::bswap() {
    const u8 *room = (const u8 *)&state.room_id;
    header.bswap();
    bswap_16(&state.owner_client_id);
    bswap_16((u16 *)&state.floor);
    state.room_id = ((u32)sl_load_le16(room) << 16) | sl_load_be16(room + 2);
    bswap_32((u32 *)&state.pos.x);
    bswap_32((u32 *)&state.pos.y);
    bswap_32((u32 *)&state.pos.z);
    bswap_32(&state.angle_y);
}
