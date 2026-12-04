// sonar-override: psov3 .text:0x803E46FC seam
// A chunk's untextured strips of the environment pass, on the game's path for the draws the chunk draws' seam leaves to
// it (preburst_chunk_leaf): no seam draws them yet, so each strip is counted as left (preburst_draw_left), with GX's
// vertex description and the vertices' writes dropped. The game's lines are kept: the list walked as the game walks it,
// each vertex its index and the skipped shorts.
#include "preburst_seam.h"

void draw_strip_pos_normal(s16 *list, ChunkCachedVertex *verts, u32 info) {
    s32 skip;
    s32 n;
    u32 count;
    (void)verts;
    skip = (info >> 14) & 3;
    count = info & 0x3FFF;
    do {
        n = *list++;
        if (n < 0) {
            n = -n;
        }
        preburst_draw_left();
        do {
            list++;
            list += skip;
        } while (--n != 0);
    } while (--count != 0);
}
