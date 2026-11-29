// sonar-override: psov3 .text:0x80290B3C seam
// The character maker's shapes relocated by their table (TCMCharacter.cpp): the game's lines, and the block's bytes
// handed to the models' seam before the base is added, so the models compiled from them are bound where they lie
// (seam/models.cpp).
#include "preburst_seam.h"

uaddr relocate_data_block_pointers(uaddr data, u32 size) {
    TRelDataFile c;
    u16 *idx;
    uaddr p;
    RelFileTrailer *h;
    u32 i;
    u32 n;
    uaddr r;
    c.data = (u8 *)data;
    c.size = size;
    h = (RelFileTrailer *)((uaddr)c.data + c.size) - 1;
    p = (uaddr)c.data;
    preburst_models_load(PREBURST_RELOCATOR_DATA_BLOCK, (const void *)data, size, NULL);
    idx = (u16 *)(h->reloc_offset + (uaddr)c.data);
    n = h->reloc_count;
    for (i = 0; i < n; i++) {
        p += *idx++ * 4;
        *(uaddr *)p += (uaddr)c.data;
    }
    r = h->root_offset + (uaddr)c.data;
    c.root = (void *)r;
    return r;
}
