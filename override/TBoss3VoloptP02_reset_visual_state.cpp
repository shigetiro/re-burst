// sonar-override: psov3 .text:0x80045928 portability
// The material's colour lies in the chunk's polygon list, which the importer puts in the host's order as 16-bit
// words (sl_ninja_chunk_list_to_host); the game keeps a byte pointer at the list and writes the colour's bytes at the
// console's offsets. On the little-endian host each 16-bit word's bytes lie the other way round, so those writes
// would land on the other byte of the word. Each byte is set by the word's value,
// the console's byte k being word k / 2's high byte when k is even. Retired when the decomp writes the colour by
// the chunk's 16-bit words (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void TBoss3VoloptP02::reset_visual_state() {
    // Sets the console's byte k of the chunk's 16-bit words by the word's value: the high byte when k is even.
    auto set_chunk_byte = [](u8 *words, s32 k, u8 v) {
        u16 *w = (u16 *)words + k / 2;
        *w = (k & 1) != 0 ? (u16)((*w & 0xFF00) | v) : (u16)((*w & 0x00FF) | (v << 8));
    };
    pulse_speed = pulse_speeds[0];
    pulse_color[0] = pulse_color_start[0];
    pulse_color[1] = pulse_color_start[1];
    pulse_color[2] = pulse_color_start[2];
    model_node_3f->evalflags &= ~8;
    model_node_44->evalflags &= ~8;
    set_chunk_byte(node_44_color, 7, 0xff);
    set_chunk_byte(node_3f_color, 7, 0xff);
}
