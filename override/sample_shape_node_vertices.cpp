// sonar-override: psov3 .text:0x803E5478 seam
// A node's vertex list blended by its row of the shape motion, then the next row. Where the kit draws the shape
// motion's tree by its morph (seam/chunk.cpp, preburst_chunk_shape_on_kit), no draw reads the list, so the node keeps
// its own and the game blends nothing; the rows step as the game's do.
#include "preburst_seam.h"
#include "pso/render/ChunkModelDraw.h"

void sample_shape_node_vertices(void **src, void **dst) {
    if (preburst_chunk_shape_on_kit())
        *dst = *src;
    else
        sample_shape_vertices(src, dst);
    advance_shape_motion_row();
}
