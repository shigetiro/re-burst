// sonar-override: psov3 .text:0x803D7740 portability
// A motion's rows are its mdata, an NJS_MDATA2 or NJS_MDATA3 for each node: the channels' key pointers, then their key
// counts. The importer lays them out at the host's sizes (importer/ninja.cpp), so a row's pointers are pointer-wide
// and the row is padded to a pointer, as sizeof NJS_MDATA2 is, where the console's row was two 4-byte words a channel.
// Everything else is the game's.
void set_motion_row_stride(s32 channels) {
    s32 size = channels * (s32)sizeof(void *);
    u8 *row;
    current_motion_context->key_list_size = size;
    current_motion_context->row_size = (size + channels * 4 + (s32)alignof(void *) - 1) & -(s32)alignof(void *);
    row = current_motion_context->row;
    current_motion_context->keys = (void **)row;
    current_motion_context->key_counts = (u32 *)(row + current_motion_context->key_list_size);
    current_motion_context->channel = 0;
}
