// sonar-override: psov3 .text:0x80362638 portability
// The material's colour lies in the chunk's polygon list, which the importer puts in the host's order as 16-bit
// words (sl_ninja_chunk_list_to_host); the game keeps a byte pointer at the list and writes the colour's bytes at the
// console's offsets. On the little-endian host each 16-bit word's bytes lie the other way round, so those writes
// would land on the other byte of the word. Each byte is set by the word's value,
// the console's byte k being word k / 2's high byte when k is even. Retired when the decomp writes the colour by
// the chunk's 16-bit words (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
void TObjEneEpsilonBody::set_guard_part_colors(NJS_ARGB *color) {
    // Sets the console's byte k of the chunk's 16-bit words by the word's value: the high byte when k is even.
    auto set_chunk_byte = [](u8 *words, s32 k, u8 v) {
        u16 *w = (u16 *)words + k / 2;
        *w = (k & 1) != 0 ? (u16)((*w & 0xFF00) | v) : (u16)((*w & 0x00FF) | (v << 8));
    };
    s32 i;
    for (i = 0; i < ARRAY_COUNT(epsilon_guard_part_color_table); i++) {
        set_chunk_byte(epsilon_guard_part_color_table[i], 7, color->r);
        set_chunk_byte(epsilon_guard_part_color_table[i], 4, color->g);
        set_chunk_byte(epsilon_guard_part_color_table[i], 5, color->b);
    }
}
