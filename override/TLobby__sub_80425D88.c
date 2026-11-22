// sonar-override: psov3 .text:0x80425D88 portability
// The original sends the byte itself as the message, converted straight to a pointer, which a host rejects from a type
// narrower than its pointers. It converts through uaddr.
void TLobby__sub_80425D88(u8 v) {
    network_message_pending_count++;
    OSSendMessage(lbl_805CF380, (void *)(uaddr)v, 0);
}
