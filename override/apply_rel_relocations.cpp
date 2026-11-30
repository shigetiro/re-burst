// sonar-override: psov3 .text:0x800F9C00 seam
// A relocatable file relocated by its table: the game's lines, and the file's bytes handed to the models' seam before
// the base is added, so the models compiled from them are bound where they lie (seam/models.cpp), with the file's name
// when its TRelDataFile was named for it (TObject's name is then the file's own). In a build with AddressSanitizer the
// gaps the host's file lists, the bytes of a scene its root does not reach, are then poisoned (seam/pool_marks.c).
#include "preburst_seam.h"

void *apply_rel_relocations(TRelDataFile *file) {
    u16 *offsets;
    u8 *cur;
    RelFileTrailer *trailer;
    u8 *data;

    data = file->data;
    trailer = (RelFileTrailer *)(data + file->size) - 1;
    offsets = (u16 *)(trailer->reloc_offset + (uaddr)data);
    cur = data;
    preburst_models_load(PREBURST_RELOCATOR_REL, data, file->size, file->m_name == file->name ? file->name : NULL);
    u32 n = trailer->reloc_count;
    u32 i;
    for (i = 0; i < n; i++) {
        cur += *offsets++ * 4;
        *(uaddr *)cur += (uaddr)file->data;
    }
    file->root = (void *)(trailer->root_offset + (uaddr)file->data);
#ifdef PREBURST_POOL_MARKS
    preburst_rel_gaps_poison(data, file->size);
#endif
    return file->root;
}
