// sonar-override: psov3 .text:0x800F9BAC portability
// The importer lays out each file the game relocates for the host (importer/walk.cpp), here a text pair's .pr2 and
// the .pr3's table: each pointer a pointer-wide offset from the data's start, and the table's trailer and steps in the
// host's order, the steps still counting 4-byte words. So the base is added to a pointer-wide word here, where the
// console's pointer was the 4-byte word. Everything else is the game's.
void *apply_pointer_relocations(TRelDataFile *file, RelFileTrailer *relocs) {
    u32 i;
    u32 n = relocs->reloc_count;
    u16 *offsets = (u16 *)(relocs + 1);
    u32 *p = (u32 *)file->data;

    for (i = 0; i < n; i++) {
        p += *offsets++;
        *(uaddr *)p += (uaddr)file->data;
    }
    file->root = (void *)(relocs->root_offset + (uaddr)file->data);
    return file->root;
}
