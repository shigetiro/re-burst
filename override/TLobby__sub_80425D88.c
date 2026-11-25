// sonar-override: psov3 .text:0x80425D88 portability
// The original sends the byte itself as the message, converted straight to a pointer, which a host rejects from a type
// narrower than its pointers. It converts through uaddr.
void signal_network_message(u8 v) {
    network_message_pending_count++;
    OSSendMessage(&transport_message_queue.queue, (OSMessage)(uaddr)v, OS_MESSAGE_NOBLOCK);
}
