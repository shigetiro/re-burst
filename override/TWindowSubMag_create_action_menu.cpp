// sonar-override: psov3 .text:0x8027B62C portability
// The mag's action menu, as the game's own, with is_mag_full's bool read as a bool. The original calls is_mag_full
// through a cast of its name to a function that returns s32. On the console the callee's 0 or 1 filled the register;
// on the host a bool fills one byte of it and the word's other bits are what the call before left, so a build that
// makes the call (Clang's) reads a mag that may be fed as full and grays its feed entry out, and one that inlines
// the callee (GCC's) does not. A stopgap for this one call: the class is every call through a cast of a function's
// name to a type that reads a wider result than the definition returns, which no declaration check sees, since the
// unit's declaration agrees. A rule of sonarlib's rewrite passes that makes such a call by the function's own type
// fixes every site and retires this override; so does pso-decomp calling is_mag_full(item) by its own type.
void *TWindowSubMag::create_action_menu(s32 id) {
    MagStats stats;
    TWindowMenu *window;
    TItemMag *item;
    stats.init();
    item = static_cast<TItemMag *>(find_item_by_id(id));
    window = create_titled_window_menu(get_window_layout_position(8), 2,
                                       TWindowSubStatusDisp::get_message_10(TEXT_MENU_SELECT_TITLE), client_id);
    window->set_depth(get_main_menu_layer_depth(parent, 1));
    if (is_mag_full(item)) {
        add_gray_text_entry(window, TWindowSubStatusDisp::get_message_10(TEXT_MENU_GIVE_ITEMS), 6,
                            MAG_MENU_ACTION_GIVE_ITEMS);
    } else {
        window->add_text_entry(TWindowSubStatusDisp::get_message_10(TEXT_MENU_GIVE_ITEMS), 6,
                               MAG_MENU_ACTION_GIVE_ITEMS);
    }
    mag->deserialize_mag(&stats);
    if (stats.get_photon_blast(0) != -1) {
        window->add_text_entry(TWindowSubStatusDisp::get_message_10(TEXT_MENU_PHOTON_BLAST), 6,
                               MAG_MENU_ACTION_PHOTON_BLAST);
    } else {
        add_gray_text_entry(window, TWindowSubStatusDisp::get_message_10(TEXT_MENU_PHOTON_BLAST), 6,
                            MAG_MENU_ACTION_PHOTON_BLAST);
    }
    window->set_flag70_bit10();
    window->update_layout_height(172.0f);
    window->align_menu_entry_positions();
    return window;
}
