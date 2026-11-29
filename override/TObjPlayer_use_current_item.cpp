// sonar-override: psov3 .text:0x801B95C8 portability
// The decompilation declares the guard's position an s32 and hands its address on as a Vec, which
// get_anim_node_position fills with 12 bytes: the console's frame had room past it, the host's does not. The position
// is declared a Vec here. Retired by the decompilation declaring it a Vec, if the function still matches.
void TObjPlayer::use_current_item() {
    Vec position;
    TItem *item;

    item = this->get_equipped_shield();
    if (item != NULL) {
        item->perform_action();
        return;
    }
    this->get_anim_node_position(0x24, &position);
    TEffGuard::create(&position);
}
