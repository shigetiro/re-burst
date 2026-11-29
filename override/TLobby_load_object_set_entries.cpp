// sonar-override: psov3 .text:0x8020B3E4 portability
// The decompilation writes the object set row's size as 68, the console's sizeof(FloorObjectSetRow); the host's row
// is 0x48, with its pointer (step 16b's E3, whose readers hand the host rows' bytes). The count is sizeof's.
// Everything else is the game's. Retired by the decompilation writing the size as sizeof(FloorObjectSetRow), if the
// function still matches.
s32 TLobby::load_object_set_entries(s32 floor, u8 *rows, s32 byte_size) {
    if (TLobby::load_floor_enemy_group_entries(floor, (FloorObjectSetRow *)rows, byte_size) == 1) {
        floor_object_set_counts[floor] = byte_size / sizeof(FloorObjectSetRow);
        return 1;
    }
    floor_object_set_counts[floor] = -1;
    return 0;
}
