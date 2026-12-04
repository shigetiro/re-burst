// sonar-override: psov3 .text:0x803E5378 portability
// A shape motion's rows are its mdata, an NJS_MDATA2 for each node: the vertex and the normal keys' pointers, then
// their counts. The importer lays them out at the host's sizes (importer/ninja.cpp, NjsShapeRow), so a row's pointers
// are pointer-wide and the row is padded to a pointer, as sizeof NJS_MDATA2 is, where the console's row was two 4-byte
// words a channel. Everything else is the game's, as set_motion_row_stride's override is for a node motion's rows.
// The decompilation's own stride from the pointer's size and alignment, channels * sizeof(void *) and the row padded
// to alignof(void *), which compiles to the console's 4 and 8 there, retires it.
void set_shape_motion_row_stride(s32 channels) {
    s32 size = channels * sizeof(void *);
    u8 *row;
    current_shape_motion_context->key_list_size = size;
    current_shape_motion_context->row_size = (size + channels * 4 + (s32)_Alignof(void *) - 1) & -(s32)_Alignof(void *);
    row = current_shape_motion_context->row;
    current_shape_motion_context->keys = (void **)row;
    current_shape_motion_context->key_counts = (u32 *)(row + current_shape_motion_context->key_list_size);
    current_shape_motion_context->channel = 0;
}
