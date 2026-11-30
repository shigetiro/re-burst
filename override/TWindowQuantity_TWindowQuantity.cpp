// sonar-override: psov3 .text:0x8026D000 portability
// The second layout entry's x is written at the console's offset 8, past the 16-bit flags and client and the vtable
// pointer CodeWarrior put at 4. On the host the vtable pointer is first and 8 bytes on a 64-bit host, so the offset
// lands on the flags or the pointer; the entry is written as the TWindowLayoutRect it is instead. Retired when the
// decomp writes the entry's x as its member (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
TWindowQuantity::TWindowQuantity(s32 client) : TWindowBase((u8 *)&quantity_window_layout, (s16)client, (u8 *)(get_window_layout_position(0x2A))) {
    TWindowLayoutRect *e1;
    WindowTextEntry *e0;
    const char *id;
    f32 n;
    m_name = TWindowQuantity::class_name;
    id = get_message_text(1);
    n = (f32)calc_text_width(id);
    width = calc_title_overflow_width(24.0f + (12.0f + n));
    e0 = (WindowTextEntry *)this->get_array_entry(0);
    e1 = static_cast<TWindowLayoutRect *>(this->get_array_entry(1));
    set_text_entry_string(e0, id, 0);
    e1->x = 24.0f + (12.0f + (8.0f + n));
    target_size[0] = get_base_y(width);
    this->save_position();
    if (TCameraCtrl::get_camera_id() > 2) {
        scale[0] = 0.75f;
        scale[1] = 0.75f;
    } else {
        scale[0] = 1.0f;
        scale[1] = 1.0f;
    }
}
