// sonar-override: psov3 .text:0x802B0DCC portability
// Olga Flow's empty warp, a full-screen quad. Its colors are a constant table of four zeros, which the strip's draw
// rotates in place and back (ColorLineList::draw_strip_swap_color); the console has no memory protection, and on the
// host the write into the constant table would fault. Here the draw rotates a copy of the table's four words, the same
// bytes. Everything else is the game's.
void draw_empty_warp_overlay(void) {
    ColorLineList list;
    u32 colors[4];
    memcpy(colors, empty_warp_overlay_zero_vec, sizeof(colors));
    list.colors = colors;
    list.tex = NULL;
    list.count = 4;
    list.verts = (ColorLineVertex *)empty_warp_overlay_vertices;
    set_depth_buffer_settings_1();
    list.draw_strip_swap_color(4, 2, -1.0f);
    restore_saved_depth_alpha_state();
}
