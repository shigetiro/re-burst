// sonar-override: psov3 .text:0x801057A8 portability
// Call add_item_condition with its real (s16, f32, f32, s16, TItemData *) signature rather than casting it to
// (s32, s32, TItemData *, f32, f32). PowerPC and SysV x86-64/ARM64 pass integer and float parameters in separate
// register files so the cast matched by accident, whereas Windows x64 shares positional slots and passed the float z
// on the stack where add_item_condition reads TItemData *item, crashing TItemData::copy_from on every item drop.
// Retired once pso-decomp calls add_item_condition directly without the mismatched cast.
TItem *spawn_dropped_item_from_msg(FloorItem *drop, s32 quiet) {
    TItem *item;
    s8 me;
    s32 act;
    u8 ok;
    item = NULL;
    if (drop != NULL) {
        me = get_current_floor();
        act = is_local_player_off_current_floor();
        ok = 0;
        if (drop->floor == me && act != 1) {
            ok = 1;
        }
        if (ok != 0) {
            item = construct_item(&drop->item);
            if (item != NULL) {
                item->position.x = drop->x;
                item->position.z = drop->z;
                item->room = drop->room_id;
                item->place_on_ground(drop->floor, &item->position.x, 1);
            }
        }
        if (quiet == 0) {
            add_item_condition(drop->floor, drop->x, drop->z, drop->room_id, &drop->item);
        }
    }
    return item;
}
