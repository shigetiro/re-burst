// sonar-override: psov3 .text:0x800F9BAC seam
// A file relocated by a table that lies apart from it: the game's lines, and the file's bytes handed to the models'
// seam before the base is added, so the models compiled from them are bound where they lie (seam/models.cpp), with
// the file's name when its TRelDataFile was named for it.
#include "preburst_seam.h"

void *apply_pointer_relocations(TRelDataFile *file, RelFileTrailer *relocs) {
    u32 i;
    u32 n = relocs->reloc_count;
    u16 *offsets = (u16 *)(relocs + 1);
    u32 *p = (u32 *)file->data;
    preburst_models_load(PREBURST_RELOCATOR_POINTERS, file->data, file->size,
                         file->m_name == file->name ? file->name : NULL);

    for (i = 0; i < n; i++) {
        p += *offsets++;
        *(uaddr *)p += (uaddr)file->data;
    }
    file->root = (void *)(relocs->root_offset + (uaddr)file->data);
    return file->root;
}
