// sonar-override: psov3 .text:0x803FE6CC portability
// The original calls write_network_u16_be through a view of its own with a whole word, where the unit's headers
// declare it with a u16: a C host rejects the two types of one function. The call goes through the header's, which
// keeps the length's low half, as before.
s16 ppp_fsm_send_packet(PppFsm *self, u8 code, int reply_identifier, PppFrame *payload) {
    PppFsm *fsm = self;
    PppBuffers *buffers;
    PppProtoBlocks *link = fsm->blocks;
    s32 command;
    u8 *length_field;
    s32 identifier;
    uaddr payload_length;

    if (payload == NULL) {
        PppFrame *empty = ppp_buffers.reply;
        empty->data = (u8 *)empty + ((*(buffers = &ppp_buffers)).headroom + 0x83 & ~3);
        payload = ppp_frame_clear_length(empty);
    }
    switch (command = code) {
    case 1:
    case 5:
    case 9:
        fsm->id = link->next_identifier;
    case 8:
    case 11:
        identifier = link->next_identifier;
        link->next_identifier = identifier + 1;
        break;
    case 2:
    case 3:
    case 4:
    case 6:
    case 7:
    case 10:
        identifier = reply_identifier;
        break;
    default:
        return -1;
    }
    switch (command) {
    case 9:
    case 10:
    case 11:
        write_network_u32_be(payload->data, ((LcpOpts *)fsm->opts)->local.got.magic);
        break;
    }
    payload_length = ppp_frame_length(payload);
    {
        PppFrame *saved_frame = payload;
        /* Reuse the payload register for the length before restoring the frame. */
        payload = (PppFrame *)(payload_length + 4);
        {
            PppFrame *output = alloc_from_buffer(saved_frame, 4);
            u8 *data = output->data;
            *data++ = code;
            *data++ = identifier;
            length_field = data;
            write_network_u16_be(length_field, (uaddr)payload);
            payload = output;
        }
    }
    if (payload == NULL) {
        return -1;
    }
    {
        s16 count = link->tx_counts[fsm->proto->tx_counter_index];
        link->tx_counts[fsm->proto->tx_counter_index] = count + 1;
    }
    return ppp_output_protocol(0, 0, fsm->proto->proto, payload);
}
