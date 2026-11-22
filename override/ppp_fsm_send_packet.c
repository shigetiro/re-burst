// sonar-override: psov3 .text:0x803FE6CC portability
// The original calls get_field_4 and write_network_u16_be through views of its own with whole words, where the
// unit's headers declare them with u16s: a C host rejects the two types of one function. The u16 result widens
// with zeros, and the definition keeps the length's low half, as before.
s16 ppp_fsm_send_packet(void *self, u8 code, int reply_identifier, void *payload) {
    PppFsm *fsm = (PppFsm *)self;
    PppBuffers *buffers;
    PppFsmLink *link = (PppFsmLink *)fsm->sub;
    s32 command;
    u8 *length_field;
    s32 identifier;
    uaddr payload_length;

    if (payload == NULL) {
        PppFrame *empty = lbl_805C04A8.reply;
        empty->data = (u8 *)empty + ((*(buffers = &lbl_805C04A8)).headroom + 0x83 & ~3);
        payload = (void *)ppp_frame_clear_length(empty);
    }
    switch (command = (u8)code) {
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
        write_network_u32_be(((PppFrame *)payload)->data, ((LcpOpts *)fsm->opts)->local.got.magic);
        break;
    }
    payload_length = get_field_4(payload);
    {
        PppFrame *saved_frame = (PppFrame *)payload;
        payload = (void *)(payload_length + 4);
        {
            PppFrame *output = (PppFrame *)alloc_from_buffer((0, (void *)saved_frame), 4);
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
        s16 count = link->transmitted[fsm->proto->b8];
        link->transmitted[fsm->proto->b8] = count + 1;
    }
    return TLobby__sub_80406624(0, 0, fsm->proto->proto, payload);
}
