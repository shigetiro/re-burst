// sonar-override: psov3 .text:0x803E549C seam
// A chunk's textured strips with vertex colors, on the game's path for the draws the chunk draws' seam leaves to it
// (preburst_chunk_leaf): no seam draws them yet, so each strip the game would draw is counted as left
// (preburst_draw_left), with GX's vertex description and formats and the vertices' writes dropped. The game's lines are
// kept: the pass's blend flags tested and cleared, and the list walked as the game walks it, each vertex its index, s
// and t and the extra shorts.
#include "preburst_seam.h"

void draw_chunk_color_tex_strips(s16 *list, ChunkCachedVertex *verts, u32 flags, s32 big) {
    s32 draw;
    u32 count;
    s32 extra;
    s32 n;

    (void)verts, (void)big;
    draw = 1;
    extra = (flags >> 14) & 3;
    count = flags & 0x3FFF;
    if (chunk_render_flags != 0) {
        if (chunk_render_flags & 1) {
            if (chunk_render_flags & 0x200) {
                clear_chunk_strip_blend_flags();
                draw = 0;
            }
        } else if ((chunk_render_flags & 2) && (chunk_render_flags & 0x400)) {
            clear_chunk_strip_blend_flags();
            draw = 0;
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
            list += extra;
        } while (--n != 0);
    } while (--count != 0);
}
