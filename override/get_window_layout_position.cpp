// sonar-override: psov3 .text:0x8026CBB8 portability
// Guards split-screen layout table lookups (92 entries in window_layout_position_table and
// window_layout_position_table_two_views) against out-of-bounds indices such as TWindowBreakIn's index 170,
// falling back to window_layout_rect_table (210 entries) instead of reading past static rodata on the host.
NJS_POINT2 *get_window_layout_position(s32 idx) {
    if (is_split_screen() && idx >= 0 && idx < 92) {
        return const_cast<NJS_POINT2 *>((TCameraCtrl::get_camera_view_count() == 2)
                                            ? &window_layout_position_table_two_views[idx]
                                            : &window_layout_position_table[idx]);
    }
    return const_cast<NJS_POINT2 *>(&window_layout_rect_table[idx]);
}
