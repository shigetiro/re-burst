// sonar-override: psov3 .text:0x8023FFB8 portability
// On memory-constrained console targets (Dreamcast 16 MB standard RAM), temporary sound bank staging buffers
// (especially the 200-600 KiB .samp file that sndPushGroup immediately uploads to VRAM ARAM and frees) can exceed the
// largest contiguous cell in sys_heap_handle while the C heap still has ample headroom. Fall back to std::malloc when
// xmalloc returns NULL; free_to_sys_heap dispatches non-console blocks back to std::free via preburst_heap_owns.
#include <cri/adx/Adxf.h>
#include "pso/audio/SoundBankTables.h"
#include "pso/audio/SoundControlState.h"
#include "pso/system/memory.h"

#if defined(__DREAMCAST__)
#include <malloc.h>
#endif

s32 SoundControlState::start_sound_bank_load(int id) {
    s32 i;
    s32 ret;
    if (ents[id].file_data[3] != 0) {
        xfree(ents[id].file_data[3]);
        ents[id].file_data[3] = 0;
    }
    if (ents[id].file_data[2] != 0) {
        xfree(ents[id].file_data[2]);
        ents[id].file_data[2] = 0;
    }
    if (ents[id].file_data[1] != 0) {
        xfree(ents[id].file_data[1]);
        ents[id].file_data[1] = 0;
    }
    if (ents[id].file_data[0] != 0) {
        xfree(ents[id].file_data[0]);
        ents[id].file_data[0] = 0;
    }
    for (i = 0; i < ARRAY_COUNT(bank_file_sizes); i++) {
        bank_file_sizes[i] = sound_bank_file_sizes[sound_bank_file_indices[id][i]];
        bank_file_sizes[i] = (bank_file_sizes[i] + 0x7FF) & ~0x7FF;
        ents[id].file_data[i] = xmalloc(bank_file_sizes[i]);
#if defined(__DREAMCAST__)
        if (ents[id].file_data[i] == 0) {
            ents[id].file_data[i] = memalign(32, bank_file_sizes[i]);
        }
#endif
        if (ents[id].file_data[i] == 0) {
            ret = 3;
            goto fail;
        }
        ents[id].file_index[i] = sound_bank_file_indices[id][i];
        bank_file_handles[i] = ADXF_OpenAfs(0, sound_bank_file_indices[id][i]);
        if (bank_file_handles[i] == NULL) {
            ret = 2;
            goto fail;
        }
    }
    for (i = 0; i < ARRAY_COUNT(bank_file_handles); i++) {
        ADXF_ReadNw(bank_file_handles[i], (s32)(bank_file_sizes[i] / 0x800), ents[id].file_data[i]);
        set_entry_params(&bank_file_handles[i], i, bank_file_sizes[i] / 0x800, ents[id].file_data[i]);
    }
    return 0;
fail:
    for (i = 0; i < ARRAY_COUNT(bank_file_handles); i++) {
        if (bank_file_handles[i] != NULL) {
            ADXF_Close(bank_file_handles[i]);
            bank_file_handles[i] = NULL;
        }
    }
    if (ents[id].file_data[3] != 0) {
        xfree(ents[id].file_data[3]);
        ents[id].file_data[3] = 0;
    }
    if (ents[id].file_data[2] != 0) {
        xfree(ents[id].file_data[2]);
        ents[id].file_data[2] = 0;
    }
    if (ents[id].file_data[1] != 0) {
        xfree(ents[id].file_data[1]);
        ents[id].file_data[1] = 0;
    }
    if (ents[id].file_data[0] != 0) {
        xfree(ents[id].file_data[0]);
        ents[id].file_data[0] = 0;
    }
    return ret;
}
