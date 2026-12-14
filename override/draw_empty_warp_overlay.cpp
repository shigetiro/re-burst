// sonar-override: psov3 .text:0x802B0DCC portability
// Olga Flow's empty warp, a full-screen quad. Its colors are a constant table of four zeros, which the strip's draw
// rotates in place and back (ColorLineList::draw_strip_swap_color); the console has no memory protection, and on the
// host the write into the constant table would fault. Here the draw rotates a copy of the table's four words, the same
// bytes. Everything else is the game's.
void draw_empty_warp_overlay(void) {
    NJS_POINT2COL list;
    NJS_COLOR colors[4];
    memcpy(colors, empty_warp_overlay_zero_vec, sizeof(colors));
    list.col = colors;
    list.tex = NULL;
    list.num = 4;
    list.p = empty_warp_overlay_vertices;
    set_depth_buffer_settings_1();
    draw_strip_swap_color(&list, 4, 2, -1.0f);
    restore_saved_depth_alpha_state();
}
