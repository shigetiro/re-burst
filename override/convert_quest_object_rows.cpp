// sonar-override: psov3 .text:0x801F3AD8 portability
// The decompilation writes the object set row's size as 68, the console's sizeof(FloorObjectSetRow); the host's row
// is 0x48, with its pointer (step 16b's E3, whose handle_msg_type1 hands the host rows' bytes). The count is sizeof's.
// Everything else is the game's. Retired by the decompilation writing the size as sizeof(FloorObjectSetRow), if the
// function still matches.
void convert_quest_object_rows(FloorObjectSetRow *rows, u32 byte_size) {
    FloorObjectSetRow *p = rows;
    u32 count = byte_size / sizeof(FloorObjectSetRow);
    u32 i;
    for (i = 0; i < count; ++i, p++) {
        swap_object_row_endian(p);
        p->flags = 0;
    }
}
