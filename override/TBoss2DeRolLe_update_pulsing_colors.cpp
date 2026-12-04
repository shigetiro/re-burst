// sonar-override: psov3 .text:0x80033684 portability
// The shell's material colours lie in the chunks' polygon lists, which the importer puts in the host's order as 16-bit
// words (sl_ninja_chunk_list_to_host); the game keeps u32 pointers at them and stores each colour whole, its halves
// swapped first as the chunk wants them. The console's store puts the word's high half first, as the chunk's words
// lie; on the little-endian host a 32-bit store puts the halves the other way round, undoing the game's swap. Each
// colour is stored as the chunk's two 16-bit words, high first. SWAP_COLOR_HALVES is the unit's, defined again here
// for the splice. Retired when the decomp writes the colours as the chunk's 16-bit words
// (pso-decomp-puns-e8000a1d.md). Everything else is the game's.
#ifndef SWAP_COLOR_HALVES
#define SWAP_COLOR_HALVES(x) ((((x) & 0xFF00) << 16) | ((x) >> 16) | (((x) & 0xFF) << 16))
#endif

void TBoss2DeRolLe::update_pulsing_colors() {
    s32 i;
    f32 t;
    u8 v;
    u32 c;
    u32 word;
    f32 ph;
    t = pulse_phase;
    if (t > 1.0f) {
        t = 2.0f - t;
    }
    v = __cvt_fp2unsigned(255.0f * __fmadds(0.9f, t, 0.1f));
    c = 0xFF000000;
    c |= v << 16;
    c |= v >> 2;
    word = SWAP_COLOR_HALVES(c);
    ((u16 *)boss2_derolle_primary_color_targets[0])[0] = (u16)(word >> 16);
    ((u16 *)boss2_derolle_primary_color_targets[0])[1] = (u16)word;
    ((u16 *)boss2_derolle_primary_color_targets[2])[0] = (u16)(word >> 16);
    ((u16 *)boss2_derolle_primary_color_targets[2])[1] = (u16)word;
    c = 0xFF000000;
    c |= v << 16;
    c |= v << 8;
    word = SWAP_COLOR_HALVES(c);
    ((u16 *)boss2_derolle_primary_color_targets[1])[0] = (u16)(word >> 16);
    ((u16 *)boss2_derolle_primary_color_targets[1])[1] = (u16)word;
    ph = pulse_phase;
    for (i = 0; i < 10; i++) {
        ph += 0.2f;
        if (ph > 2.0f) {
            ph -= 2.0f;
        }
        t = ph;
        if (ph > 1.0f) {
            t = 2.0f - ph;
        }
        v = __cvt_fp2unsigned(255.0f * __fmadds(0.9f, t, 0.1f));
        c = 0xFF000000;
        c |= v << 16;
        c |= v << 8;
        word = SWAP_COLOR_HALVES(c);
        ((u16 *)boss2_derolle_segment_color_targets[i])[0] = (u16)(word >> 16);
        ((u16 *)boss2_derolle_segment_color_targets[i])[1] = (u16)word;
    }
}
