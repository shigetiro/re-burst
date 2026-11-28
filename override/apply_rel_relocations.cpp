// sonar-override: psov3 .text:0x800F9C00 portability
// The importer lays out each file the game relocates for the host (importer/walk.cpp): each pointer a pointer-wide
// offset from the data's start, and the table's trailer and steps in the host's order, the steps still counting
// 4-byte words. So the base is added to a pointer-wide word here, where the console's pointer was the 4-byte word.
// Everything else is the game's.
void *apply_rel_relocations(TRelDataFile *file) {
    u16 *offsets;
    u8 *cur;
    RelFileTrailer *trailer;
    u8 *data;

    data = file->data;
    trailer = (RelFileTrailer *)(data + file->size) - 1;
    offsets = (u16 *)(trailer->reloc_offset + (uaddr)data);
    cur = data;
    u32 n = trailer->reloc_count;
    u32 i;
    for (i = 0; i < n; i++) {
        cur += *offsets++ * 4;
        *(uaddr *)cur += (uaddr)file->data;
    }
    file->root = (void *)(trailer->root_offset + (uaddr)file->data);
    return file->root;
}
