// sonar-override: psov3 .text:0x8028FAEC portability
// The samples' order, as the game's own, with reset_invalid_proportions given the proportions it checks, as
// blend_creation_proportion_shapes's override says: on the console r3 still held point at the call. The check may
// write the proportions back to zero, as the console's did through the same pointer.
void get_sorted_character_proportion_samples(const f32 *point, s32 *samples) {
    s32 j;
    s32 y;
    s32 x;
    s32 i;
    reinterpret_cast<s32 (*)(f32 *)>(reset_invalid_proportions)(const_cast<f32 *>(point));
    map_shape_region_samples(find_shape_triangle_region(point), samples);
    for (i = 0; i < 2; i++) {
        for (j = 2; j > i; j--) {
            x = samples[j];
            y = samples[j - 1];
            if (x < y) {
                samples[j - 1] = x;
                samples[j] = y;
            }
        }
    }
}
