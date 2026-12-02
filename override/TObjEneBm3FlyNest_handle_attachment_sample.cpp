// sonar-override: psov3 .text:0x800B2948 portability
// The fly nest's sample of its eight carry points, as the game's own, with the table's index kept inside the table.
// The original reads bm3_fly_nest_attachment_sample_table[bm3_fly_nest_attachment_index] once more after the eighth
// match, at index 8, one word past the table's end. On the console that word is the first of the string after it in
// .rodata ("TObj", 0x544F626A), which no node index reaches, so the sample stops at eight. On the host the word past
// the table is whatever the build put there; a small one matches a node and writes a ninth point past carry_origins.
// Comparing the index with the table's length first gives the console's result on every build. pso-decomp bounding
// the read (or sizing the table to the console's nine words) retires this override.
void TObjEneBm3FlyNest::handle_attachment_sample(NJS_OBJECT *object) {
    Vec *pos;
    if (bm3_fly_nest_attachment_index < 8 &&
        bm3_fly_nest_node_index == bm3_fly_nest_attachment_sample_table[bm3_fly_nest_attachment_index]) {
        pos = bm3_fly_nest_sample_cursor;
        bm3_fly_nest_attachment_index += 1;
        bm3_fly_nest_sample_cursor = pos + 1;
        forward_transform_to_view(&bm3_fly_nest_attachment_sample_origin, pos);
    }
    TObjEneBm3FlyNest::capture_attachment(object);
}
