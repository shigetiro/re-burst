// sonar-override: psov3 .text:0x80426448 portability
// The original passes the length through a pointer conversion, which a host's wider pointer rejects; it is the length.
s16 post_send_message(void *data, u16 len) {
    u32 size = len;
    u8 *buf;
    NetworkPacketBufferDescriptor *msg;
    buf = alloc_packet_buffer_locked(size);
    if (buf == NULL) {
        return -1;
    }
    NetMemcpy(buf, data, size);
    msg = find_packet_buffer_locked(buf);
    if (msg != NULL) {
        msg->queued_length = size;
        OSSendMessage(&exi_send_queue.queue, msg, OS_MESSAGE_NOBLOCK);
    }
    return 0;
}
