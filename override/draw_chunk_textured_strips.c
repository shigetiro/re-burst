// sonar-override: psov3 .text:0x803E352C seam
// A chunk's textured strips, on the game's path for the draws the chunk draws' seam leaves to it (preburst_chunk_leaf):
// no seam draws them yet, so each strip the game would draw is counted as left (preburst_draw_left), with GX's vertex
// description and format and the vertices' writes dropped. The game's lines are kept: the pass's blend flags tested and
// cleared, and the list walked as the game walks it, each vertex its index, s and t and the skipped shorts.
#include "preburst_seam.h"

void draw_chunk_textured_strips(s16 *list, ChunkCachedVertex *verts, u32 info, s32 large) {
    s32 skip;
    s32 n;
    s32 draw;
    u32 count;
    (void)verts, (void)large;
    draw = 1;
    skip = (info >> 14) & 3;
    count = info & 0x3FFF;
    if (chunk_render_flags != 0) {
        if (chunk_render_flags & 1) {
            if (chunk_render_flags & 0x200) {
                clear_chunk_strip_blend_flags();
                draw = 0;
            }
        } else if (chunk_render_flags & 2) {
            if (chunk_render_flags & 0x400) {
                clear_chunk_strip_blend_flags();
                draw = 0;
            }
        }
    }
    clear_chunk_strip_blend_flags();
    do {
        n = *list++;
        if (n < 0) {
            n = -n;
        }
        if (draw) {
            preburst_draw_left();
        }
        do {
            list += 3;
            list += skip;
        } while (--n != 0);
    } while (--count != 0);
}
