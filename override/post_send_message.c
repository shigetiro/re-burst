// sonar-override: psov3 .text:0x80426448 portability
// The original passes the length through a pointer conversion, which a host's wider pointer rejects; it is the length.
s16 post_send_message(void *data, u16 len) {
    u8 *buf;
    NetworkPacketBufferDescriptor *msg;
    buf = TLobby__sub_8042558C(len);
    if (buf == NULL) {
        return -1;
    }
    NetMemcpy(buf, data, len);
    msg = TLobby__sub_804256B8(buf);
    if (msg != NULL) {
        msg->queued_length = (s32)len;
        OSSendMessage((void *) (((s32 *)&lbl_805CF240)), msg, 0);
    }
    return 0;
}
