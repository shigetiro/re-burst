// sonar-override: psov3 .text:0x801E7ECC portability
// The opcode's arguments are qst_args[0] and [1], QuestValue unions that the argument loader writes as .i: the
// console's words at 0 and 4, read here as ((s32 *)&qst_args)[0] and [1]. On the host a QuestValue holds a pointer and
// is 8 bytes, so word 1 was the high half of the item's ID and the wrap's color always 0. Each argument is read as its
// element's .i (layout pass, pso-decomp-layout2-e8000a1d.md). Retired when the decomp reads qst_args[0].i and
// qst_args[1].i. Everything else is the game's.
void qst_op_wrap_item_with_color() {
    s32 id;
    s8 n;
    TObjPlayer *player;
    TItemData item;
    TItem *obj;
    id = qst_args[0].i;
    n = qst_args[1].i;
    obj = find_item_by_id(id);
    if (obj != NULL) {
        obj->copy_to_item_data(&item);
    } else {
        return;
    }
    player = get_player_by_client_id(local_client_id);
    if (player != NULL) {
        TObjPlayer::send_6x29_delete_item(player, (int)id, 1);
        item.set_wrapped();
        item.set_present_color(n);
        if (player->can_inventory_accept_item(&item) > 0) {
            player->request_inventory_item(&item);
        }
    }
}
